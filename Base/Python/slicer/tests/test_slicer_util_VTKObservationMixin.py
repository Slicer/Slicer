import unittest
import unittest.mock
import weakref

import vtk

from slicer.ScriptedLoadableModule import *
from slicer.util import VTKObservationMixin


class Foo(VTKObservationMixin):
    def __init__(self):
        VTKObservationMixin.__init__(self)
        self.ModifiedEventCount = {}

    def onObjectModified(self, caller, event):
        self.ModifiedEventCount[caller] = self.modifiedEventCount(caller) + 1

    def onObjectModifiedAgain(self, caller, event):
        self.ModifiedEventCount[caller] = self.modifiedEventCount(caller) + 1

    def modifiedEventCount(self, caller):
        if caller not in self.ModifiedEventCount:
            return 0
        return self.ModifiedEventCount[caller]


class SlicerUtilVTKObservationMixinTests(unittest.TestCase):
    def setUp(self):
        pass

    def test_addObserver(self):
        foo = Foo()
        object = vtk.vtkObject()
        object2 = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = foo.onObjectModified
        self.assertEqual(len(foo.Observations), 0)

        foo.ModifiedEventCount = {}
        foo.addObserver(object, event, callback)
        object.Modified()
        self.assertEqual(len(foo.Observations), 1)
        self.assertEqual(foo.modifiedEventCount(object), 1)
        self.assertEqual(foo.modifiedEventCount(object2), 0)

        foo.ModifiedEventCount = {}
        with self.assertWarns(UserWarning):
            foo.addObserver(object, event, callback)
        object.Modified()
        self.assertEqual(len(foo.Observations), 1)
        self.assertEqual(foo.modifiedEventCount(object), 1)
        self.assertEqual(foo.modifiedEventCount(object2), 0)

        foo.ModifiedEventCount = {}
        foo.addObserver(object, event, callback, group="a")
        object.Modified()
        self.assertEqual(len(foo.Observations), 1)
        self.assertEqual(foo.modifiedEventCount(object), 1)
        self.assertEqual(foo.modifiedEventCount(object2), 0)

        foo.ModifiedEventCount = {}
        foo.addObserver(object2, event, callback)
        object.Modified()
        self.assertEqual(len(foo.Observations), 2)
        self.assertEqual(foo.modifiedEventCount(object), 1)
        self.assertEqual(foo.modifiedEventCount(object2), 0)

        foo.ModifiedEventCount = {}
        object2.Modified()
        self.assertEqual(len(foo.Observations), 2)
        self.assertEqual(foo.modifiedEventCount(object), 0)
        self.assertEqual(foo.modifiedEventCount(object2), 1)

    def test_hasObserver(self):
        foo = Foo()
        object = vtk.vtkObject()
        object2 = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = foo.onObjectModified
        self.assertFalse(foo.hasObserver(object, event, callback))
        self.assertFalse(foo.hasObserver(object2, event, callback))

        foo.addObserver(object, event, callback)
        self.assertTrue(foo.hasObserver(object, event, callback))
        self.assertFalse(foo.hasObserver(object2, event, callback))

        foo.addObserver(object2, event, callback)
        self.assertTrue(foo.hasObserver(object, event, callback))
        self.assertTrue(foo.hasObserver(object2, event, callback))

    def test_observer(self):
        foo = Foo()
        object = vtk.vtkObject()
        object2 = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = foo.onObjectModified
        callback2 = foo.onObjectModifiedAgain
        self.assertEqual(foo.observer(event, callback), None)

        foo.addObserver(object, event, callback)
        self.assertEqual(foo.observer(event, callback), object)

        # observer function return the first observer
        foo.addObserver(object2, event, callback)
        self.assertEqual(foo.observer(event, callback), object)

        foo.addObserver(object2, event, callback2)
        self.assertEqual(foo.observer(event, callback2), object2)

    def test_getObserver(self):
        foo = Foo()
        obj = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = foo.onObjectModified

        group = "a"
        priority = 42.0

        foo.addObserver(obj, event, callback, group=group, priority=priority)
        group_, _tag, priority_ = foo.getObserver(obj, event, callback)

        self.assertEqual(group, group_)
        self.assertEqual(priority, priority_)

    def test_releaseNodes(self):
        """test_releaseNodes

        Observed vtkObjects must be deleted if all other references have been lost,
        and the observations of deleted objects must be forgotten, which releases their callbacks.
        See https://github.com/Slicer/Slicer/issues/6406 and https://github.com/Slicer/Slicer/issues/6679

        Observations must still be removable if no reference to the object is kept in Python,
        see :func:`test_removeObserver_issue6610`.
        """
        foo = Foo()
        node = vtk.vtkObject()
        callback = unittest.mock.Mock()
        receiver = Foo()
        receiverReference = weakref.ref(receiver)

        foo.addObserver(node, vtk.vtkCommand.DeleteEvent, callback)
        foo.addObserver(node, vtk.vtkCommand.ModifiedEvent, receiver.onObjectModified)
        del receiver

        self.assertEqual(len(foo.Observations), 2)
        callback.assert_not_called()
        del node
        callback.assert_called_once()
        self.assertEqual(len(foo.Observations), 0)
        self.assertIsNone(receiverReference())

    def test_removeObserversInDeleteEventCallback(self):
        """Observers can be removed in a DeleteEvent callback.

        The object that is being deleted must be skipped, even if it is observed by several mixins.
        """
        foos = [Foo(), Foo()]
        deletedObject = vtk.vtkObject()
        otherObject = vtk.vtkObject()
        numberOfObservations = []

        def onDelete(caller, event):
            for foo in foos:
                foo.removeObservers(method=onDelete)
            numberOfObservations.append([len(foo.Observations) for foo in foos])
            for foo in foos:
                foo.removeObservers()

        for foo, priority in zip(foos, [float("inf"), 0.0], strict=True):
            foo.addObserver(deletedObject, vtk.vtkCommand.DeleteEvent, onDelete, priority=priority)
            foo.addObserver(otherObject, vtk.vtkCommand.ModifiedEvent, foo.onObjectModified)

        del deletedObject
        self.assertEqual(numberOfObservations, [[1, 1], [0, 0]])
        otherObject.Modified()
        for foo in foos:
            self.assertEqual(foo.modifiedEventCount(otherObject), 0)

    def test_forwardedDeleteEvent(self):
        """Observations are kept if the DeleteEvent of another object is forwarded to the observed object."""
        foo = Foo()
        obj = vtk.vtkObject()
        foo.addObserver(obj, vtk.vtkCommand.ModifiedEvent, foo.onObjectModified)
        # Only the requested observer is added
        self.assertFalse(obj.HasObserver(vtk.vtkCommand.DeleteEvent))

        eventForwarder = vtk.vtkEventForwarderCommand()
        eventForwarder.SetTarget(obj)
        eventForwarder.Execute(None, vtk.vtkCommand.DeleteEvent, "")
        self.assertTrue(foo.hasObserver(obj, vtk.vtkCommand.ModifiedEvent, foo.onObjectModified))
        foo.removeObservers()
        obj.Modified()
        self.assertEqual(foo.modifiedEventCount(obj), 0)

    def test_wrappedDataObject(self):
        """Objects that forward attributes to a VTK object can be observed and they are released when not observed anymore.

        For example, dataset_adapter.WrapDataObject and parameter node wrapper are such objects.
        """
        from vtk.numpy_interface import dataset_adapter

        foo = Foo()
        polyData = vtk.vtkPolyData()
        wrappedPolyData = dataset_adapter.WrapDataObject(polyData)
        event = vtk.vtkCommand.ModifiedEvent
        callback = unittest.mock.Mock()

        foo.addObserver(wrappedPolyData, event, callback)
        self.assertTrue(foo.hasObserver(wrappedPolyData, event, callback))
        polyData.Modified()
        callback.assert_called_once()

        foo.removeObservers()
        polyData.Modified()
        callback.assert_called_once()

        foo.addObserver(wrappedPolyData, event, callback)
        foo.removeObserver(wrappedPolyData, event, callback)
        self.assertFalse(foo.hasObserver(wrappedPolyData, event, callback))
        polyData.Modified()
        callback.assert_called_once()

        wrappedPolyDataReference = weakref.ref(wrappedPolyData)
        del wrappedPolyData
        self.assertIsNone(wrappedPolyDataReference())

    def test_unhashableObjects(self):
        """Objects that are not hashable can be observed.

        For example, VTK data objects such as vtkPolyData are not hashable since VTK 9.4, and arrays since VTK 9.7.
        """

        class UnhashableWrapper:
            """Forwards observer methods to a VTK object."""

            __hash__ = None

            def __init__(self, obj):
                self.AddObserver = obj.AddObserver
                self.RemoveObserver = obj.RemoveObserver

        foo = Foo()
        polyData = vtk.vtkPolyData()
        imageData = vtk.vtkImageData()
        wrapper = UnhashableWrapper(imageData)
        event = vtk.vtkCommand.ModifiedEvent
        callback = unittest.mock.Mock()

        for obj in [polyData, wrapper]:
            foo.addObserver(obj, event, callback)
            self.assertTrue(foo.hasObserver(obj, event, callback))
        self.assertIs(foo.observer(event, callback), polyData)
        polyData.Modified()
        imageData.Modified()
        self.assertEqual(callback.call_count, 2)

        for obj in [polyData, wrapper]:
            foo.removeObserver(obj, event, callback)
            self.assertFalse(foo.hasObserver(obj, event, callback))
        polyData.Modified()
        imageData.Modified()
        self.assertEqual(callback.call_count, 2)

    def test_removeObserver(self):
        foo = Foo()
        object = vtk.vtkObject()
        object2 = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = foo.onObjectModified
        callback2 = foo.onObjectModifiedAgain
        self.assertEqual(len(foo.Observations), 0)

        foo.addObserver(object, event, callback)
        foo.addObserver(object2, event, callback)
        foo.addObserver(object, event, callback2)
        foo.addObserver(object2, event, callback2)
        self.assertEqual(len(foo.Observations), 4)

        foo.removeObserver(object2, event, callback)
        self.assertEqual(len(foo.Observations), 3)

        foo.removeObserver(object, event, callback)
        self.assertEqual(len(foo.Observations), 2)

        foo.removeObserver(object, event, callback2)
        self.assertEqual(len(foo.Observations), 1)

        foo.removeObserver(object2, event, callback2)
        self.assertEqual(len(foo.Observations), 0)

    def test_removeObserver_issue6610(self):
        """test_removeObserver_issue6610

        If an observer is attached to a VTK object through :class:`slicer.util.VTKObservationMixin`,
        and if that object is itself referenced by another VTK object (e.g `vtkCollection`), removing the
        observation using :func:`slicer.util.VTKObservationMixin.removeObserver()` is expected to remove
        the observer even if there was no reference to the object kept in Python.

        See https://github.com/Slicer/Slicer/issues/6610
        """
        # Case 1: A reference to the object is kept in Python
        callback = unittest.mock.Mock()
        collection = vtk.vtkCollection()
        collection.AddItem(vtk.vtkObject())

        obj = collection.GetItemAsObject(0)
        mixin = VTKObservationMixin()
        mixin.addObserver(obj, vtk.vtkCommand.ModifiedEvent, callback)

        callback.assert_not_called()
        obj.Modified()
        callback.assert_called_once()
        mixin.removeObservers()
        obj.Modified()
        callback.assert_called_once()

        # Case 2: There is no object reference kept in Python
        callback = unittest.mock.Mock()
        collection = vtk.vtkCollection()
        collection.AddItem(vtk.vtkObject())
        mixin = VTKObservationMixin()
        mixin.addObserver(collection.GetItemAsObject(0), vtk.vtkCommand.ModifiedEvent, callback)

        callback.assert_not_called()
        collection.GetItemAsObject(0).Modified()
        callback.assert_called_once()
        mixin.removeObservers()
        collection.GetItemAsObject(0).Modified()
        callback.assert_called_once()

        # Case 3: Same as case 2, but the observer is removed using another Python wrapper of the object
        callback = unittest.mock.Mock()
        collection = vtk.vtkCollection()
        collection.AddItem(vtk.vtkObject())
        mixin = VTKObservationMixin()
        mixin.addObserver(collection.GetItemAsObject(0), vtk.vtkCommand.ModifiedEvent, callback)
        otherObjects = [vtk.vtkObject() for _ in range(100)]  # use the memory of the deleted Python wrapper
        mixin.removeObserver(collection.GetItemAsObject(0), vtk.vtkCommand.ModifiedEvent, callback)
        del otherObjects
        collection.GetItemAsObject(0).Modified()
        callback.assert_not_called()

    def test_removeObservers(self):
        foo = Foo()
        object = vtk.vtkObject()
        object2 = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = foo.onObjectModified
        callback2 = foo.onObjectModifiedAgain
        self.assertEqual(len(foo.Observations), 0)

        foo.addObserver(object, event, callback)
        foo.addObserver(object2, event, callback)
        self.assertEqual(len(foo.Observations), 2)

        foo.removeObservers()
        self.assertEqual(len(foo.Observations), 0)

        foo.addObserver(object, event, callback)
        foo.addObserver(object2, event, callback)
        foo.addObserver(object2, event, callback2)
        self.assertEqual(len(foo.Observations), 3)

        foo.removeObservers(method=callback)
        self.assertEqual(len(foo.Observations), 1)

    def test_moduleWidgetMixin(self):
        class MyModule(ScriptedLoadableModuleWidget, VTKObservationMixin):
            pass

        parent = unittest.mock.Mock()
        module = MyModule(parent)

        obj = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = unittest.mock.Mock()

        module.addObserver(obj, event, callback)

        callback.assert_not_called()
        obj.Modified()
        callback.assert_called()

    def test_moduleLogicMixin(self):
        class MyModuleLogic(ScriptedLoadableModuleLogic, VTKObservationMixin):
            pass

        logic = MyModuleLogic()

        obj = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = unittest.mock.Mock()

        logic.addObserver(obj, event, callback)

        callback.assert_not_called()
        obj.Modified()
        callback.assert_called()

    def test_moduleTestMixin(self):
        class MyModuleTest(ScriptedLoadableModuleTest, VTKObservationMixin):
            pass

        test = MyModuleTest()

        obj = vtk.vtkObject()
        event = vtk.vtkCommand.ModifiedEvent
        callback = unittest.mock.Mock()

        test.addObserver(obj, event, callback)

        callback.assert_not_called()
        obj.Modified()
        callback.assert_called()

    def test_moduleTestInitCount(self):
        # if this fails, then unittest.TestCase.__init__ may have added a super().__init__() call.
        # See https://github.com/Slicer/Slicer/pull/6243#issuecomment-1061800718 for more information.

        class CountInitCalls:
            count = 0

            def __init__(self):
                super().__init__()

                self.count += 1

        class MyModuleTest(ScriptedLoadableModuleTest, CountInitCalls):
            pass

        test = MyModuleTest()
        self.assertEqual(test.count, 1)
