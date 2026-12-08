import gc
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
        """An observation must not keep its source alive (#6406, #6679)."""
        events = []

        class Receiver:
            def onDelete(self, caller, event):
                events.append(event)

        mixin = VTKObservationMixin()
        node = vtk.vtkObject()
        receiver = Receiver()
        receiverRef = weakref.ref(receiver)
        mixin.addObserver(node, vtk.vtkCommand.DeleteEvent, receiver.onDelete)
        del receiver

        del node
        self.assertEqual(events, ["DeleteEvent"])
        self.assertEqual(mixin.Observations, [])
        self.assertIsNone(receiverRef())

    def test_deleteEventDuringCleanup(self):
        mixin = VTKObservationMixin()
        source = vtk.vtkObject()
        other = vtk.vtkObject()
        callback = unittest.mock.Mock()
        mixin.addObserver(source, vtk.vtkCommand.ModifiedEvent, callback)
        mixin.addObserver(other, vtk.vtkCommand.ModifiedEvent, callback)

        # A DeleteEvent can also be forwarded by a live source.
        source.InvokeEvent(vtk.vtkCommand.DeleteEvent)
        self.assertTrue(mixin.hasObserver(source, vtk.vtkCommand.ModifiedEvent, callback))

        remaining = []

        def onDelete(caller, event):
            remaining.extend(row[0] for row in mixin.Observations)
            mixin.removeObservers(callback)

        source.AddObserver(vtk.vtkCommand.DeleteEvent, onDelete)
        del source
        self.assertEqual(remaining, [other])
        other.Modified()
        callback.assert_not_called()

    def test_unhashableSources(self):
        class UnhashableArray(vtk.vtkDoubleArray):
            # Exercise VTK 9.7 array behavior on older VTK versions too.
            __hash__ = None

        first, second = UnhashableArray(), UnhashableArray()
        mixin = VTKObservationMixin()
        callback = unittest.mock.Mock()
        event = vtk.vtkCommand.ModifiedEvent
        for array in (first, second):
            mixin.addObserver(array, event, callback)

        mixin.removeObserver(first, event, callback)
        first.Modified()
        second.Modified()
        callback.assert_called_once()
        self.assertIs(callback.call_args.args[0], second)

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
        # Case 1: The callback itself references its source. Its Python state
        # must survive garbage collection while the registration is active.
        calls = []

        def observe(source):
            def onModified(caller, event):
                calls.append(caller is source)

            mixin.addObserver(source, vtk.vtkCommand.ModifiedEvent, onModified)

        collection = vtk.vtkCollection()
        collection.AddItem(vtk.vtkObject())
        mixin = VTKObservationMixin()
        observe(collection.GetItemAsObject(0))
        gc.collect()
        collection.GetItemAsObject(0).Modified()
        mixin.removeObservers()
        collection.GetItemAsObject(0).Modified()
        self.assertEqual(calls, [True])

        # Case 2: The collection keeps the source alive across Python wrapper replacement.
        callback = unittest.mock.Mock()
        collection = vtk.vtkCollection()
        collection.AddItem(vtk.vtkObject())
        mixin = VTKObservationMixin()
        obj = collection.GetItemAsObject(0)
        wrapper = weakref.ref(obj)
        wrapperId = id(obj)
        mixin.addObserver(obj, vtk.vtkCommand.ModifiedEvent, callback)
        del obj
        self.assertIsNone(wrapper())

        # Occupy freed wrapper memory so an id-based lookup cannot pass by coincidence.
        otherWrappers = [vtk.vtkObject() for _ in range(100)]
        replacement = collection.GetItemAsObject(0)
        del otherWrappers
        self.assertNotEqual(id(replacement), wrapperId)
        self.assertTrue(mixin.hasObserver(replacement, vtk.vtkCommand.ModifiedEvent, callback))

        callback.assert_not_called()
        replacement.Modified()
        callback.assert_called_once()

        replacementRef = weakref.ref(replacement)
        callback.reset_mock()  # Release the caller saved in the mock's call arguments.
        del replacement
        self.assertIsNone(replacementRef())

        mixin.removeObservers()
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
