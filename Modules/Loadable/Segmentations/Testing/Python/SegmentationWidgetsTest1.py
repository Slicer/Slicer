import logging

import qt
import vtk

import slicer
from slicer.ScriptedLoadableModule import *


class SegmentationWidgetsTest1(ScriptedLoadableModuleTest):
    def setUp(self):
        """Do whatever is needed to reset the state - typically a scene clear will be enough."""
        slicer.mrmlScene.Clear(0)

    def runTest(self):
        """Run as few or as many tests as needed here."""
        self.setUp()
        self.test_SegmentationWidgetsTest1()

    # ------------------------------------------------------------------------------
    def test_SegmentationWidgetsTest1(self):
        # Check for modules
        self.assertIsNotNone(slicer.modules.segmentations)

        self.TestSection_00_SetupPathsAndNames()
        self.TestSection_01_GenerateInputData()
        self.TestSection_02_qMRMLSegmentsTableView()
        self.TestSection_03_qMRMLSegmentationGeometryWidget()
        self.TestSection_04_qMRMLSegmentEditorWidget()
        self.TestSection_05_qMRMLSegmentsTableViewScrollToSelection()
        self.TestSection_06_qMRMLSegmentEditorWidgetScrollToSegment()

        logging.info("Test finished")

    # ------------------------------------------------------------------------------
    def TestSection_00_SetupPathsAndNames(self):
        logging.info("Test section 0: SetupPathsAndNames")
        self.inputSegmentationNode = None

    # ------------------------------------------------------------------------------
    def TestSection_01_GenerateInputData(self):
        logging.info("Test section 1: GenerateInputData")
        self.inputSegmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")

        # Create new segments
        import random

        for segmentName in ["first", "second", "third"]:
            sphereSegment = slicer.vtkSegment()
            sphereSegment.SetName(segmentName)
            sphereSegment.SetColor(random.uniform(0.0, 1.0), random.uniform(0.0, 1.0), random.uniform(0.0, 1.0))

            sphere = vtk.vtkSphereSource()
            sphere.SetCenter(random.uniform(0, 100), random.uniform(0, 100), random.uniform(0, 100))
            sphere.SetRadius(random.uniform(20, 30))
            sphere.Update()
            spherePolyData = sphere.GetOutput()
            sphereSegment.AddRepresentation(
                slicer.vtkSegmentationConverter.GetSegmentationClosedSurfaceRepresentationName(),
                spherePolyData)

            self.inputSegmentationNode.GetSegmentation().AddSegment(sphereSegment)

        self.assertEqual(self.inputSegmentationNode.GetSegmentation().GetNumberOfSegments(), 3)

        self.inputSegmentationNode.CreateDefaultDisplayNodes()
        displayNode = self.inputSegmentationNode.GetDisplayNode()
        self.assertIsNotNone(displayNode)

    # ------------------------------------------------------------------------------
    def TestSection_02_qMRMLSegmentsTableView(self):
        logging.info("Test section 2: qMRMLSegmentsTableView")

        displayNode = self.inputSegmentationNode.GetDisplayNode()
        self.assertIsNotNone(displayNode)

        segmentIDs = self.inputSegmentationNode.GetSegmentation().GetSegmentIDs()
        firstSegmentID = segmentIDs[0]
        secondSegmentID = segmentIDs[1]
        thirdSegmentID = segmentIDs[2]

        segmentsTableView = slicer.qMRMLSegmentsTableView()
        segmentsTableView.setMRMLScene(slicer.mrmlScene)
        segmentsTableView.setSegmentationNode(self.inputSegmentationNode)
        self.assertEqual(len(segmentsTableView.displayedSegmentIDs()), 3)
        segmentsTableView.show()
        slicer.app.processEvents()
        slicer.util.delayDisplay("All shown")

        header = segmentsTableView.tableWidget().horizontalHeader()

        def clickHeader(column):
            position = qt.QPointF(
                header.sectionViewportPosition(column) + header.sectionSize(column) / 2.0,
                header.height / 2.0,
            )
            for eventType, buttons in (
                (qt.QEvent.MouseButtonPress, qt.Qt.LeftButton),
                (qt.QEvent.MouseButtonRelease, qt.Qt.NoButton),
            ):
                event = qt.QMouseEvent(eventType, position, qt.Qt.LeftButton, buttons, qt.Qt.NoModifier)
                qt.QApplication.sendEvent(header.viewport(), event)
            slicer.app.processEvents()

        def assertVisibility(expected):
            self.assertEqual([bool(displayNode.GetSegmentVisibility(segmentID)) for segmentID in segmentIDs], expected)

        segmentsTableView.setSelectedSegmentIDs([firstSegmentID])
        clickHeader(1)
        assertVisibility([True, True, True])
        clickHeader(0)
        assertVisibility([False, False, False])
        clickHeader(0)
        assertVisibility([True, True, True])
        self.assertEqual(segmentsTableView.selectedSegmentIDs(), [firstSegmentID])

        # A mixed state hides all displayed segments, including with an explicit row filter.
        displayNode.SetSegmentVisibility(firstSegmentID, False)
        segmentsTableView.setHideSegments([thirdSegmentID])
        clickHeader(0)
        assertVisibility([False, False, True])
        clickHeader(0)
        assertVisibility([True, True, True])
        segmentsTableView.setHideSegments([])

        # Visibility is based on the eye icon, including per-view visibility settings.
        for segmentID in segmentIDs:
            displayNode.SetSegmentVisibility3D(segmentID, False)
            displayNode.SetSegmentVisibility2DFill(segmentID, False)
            displayNode.SetSegmentVisibility2DOutline(segmentID, False)
        clickHeader(0)
        assertVisibility([True, True, True])
        for segmentID in segmentIDs:
            self.assertTrue(displayNode.GetSegmentVisibility3D(segmentID))
            self.assertTrue(displayNode.GetSegmentVisibility2DFill(segmentID))
            self.assertTrue(displayNode.GetSegmentVisibility2DOutline(segmentID))

        segmentsTableView.filterBarVisible = True
        segmentsTableView.textFilter = "third"
        clickHeader(0)
        assertVisibility([True, True, False])
        clickHeader(0)
        assertVisibility([True, True, True])
        segmentsTableView.textFilter = "no matching segment"
        clickHeader(0)
        assertVisibility([True, True, True])
        segmentsTableView.textFilter = ""
        segmentsTableView.filterBarVisible = False

        segmentsTableView.setHideSegments([secondSegmentID])
        self.assertEqual(len(segmentsTableView.displayedSegmentIDs()), 2)
        slicer.app.processEvents()
        slicer.util.delayDisplay("Hidden 'second'")

        segmentsTableView.setHideSegments([])
        segmentsTableView.filterBarVisible = True
        segmentsTableView.textFilter = "third"
        self.assertEqual(len(segmentsTableView.displayedSegmentIDs()), 1)
        slicer.app.processEvents()
        slicer.util.delayDisplay("All but 'third' filtered")

        segmentsTableView.textFilter = ""
        firstSegment = self.inputSegmentationNode.GetSegmentation().GetSegment(firstSegmentID)
        logic = slicer.modules.segmentations.logic()
        logic.SetSegmentStatus(firstSegment, logic.InProgress)
        sortFilterProxyModel = segmentsTableView.sortFilterProxyModel()
        sortFilterProxyModel.setShowStatus(logic.NotStarted, True)
        self.assertEqual(len(segmentsTableView.displayedSegmentIDs()), 2)
        slicer.app.processEvents()
        slicer.util.delayDisplay("'NotStarted' shown")

        segmentsTableView.setSelectedSegmentIDs([thirdSegmentID])
        segmentsTableView.setHideSegments([secondSegmentID])
        segmentsTableView.showOnlySelectedSegments()
        self.assertEqual(displayNode.GetSegmentVisibility(firstSegmentID), False)
        self.assertEqual(displayNode.GetSegmentVisibility(secondSegmentID), True)
        self.assertEqual(displayNode.GetSegmentVisibility(thirdSegmentID), True)
        slicer.app.processEvents()
        slicer.util.delayDisplay("Show only selected segments")

        displayNode.SetSegmentVisibility(firstSegmentID, True)
        displayNode.SetSegmentVisibility(secondSegmentID, True)
        displayNode.SetSegmentVisibility(thirdSegmentID, True)
        segmentsTableView.filterBarVisible = False
        segmentsTableView.setHideSegments([])

        # Reset the filtering parameters in the segmentation node to avoid interference with other tests that
        # use this segmentation node
        self.inputSegmentationNode.SetSegmentListFilterEnabled(False)
        self.inputSegmentationNode.SetSegmentListFilterOptions("")

        # Reordering segments must keep the visibility, color and status buttons of every row
        # associated with their segment (see issue #9540)
        slicer.app.processEvents()
        tableWidget = segmentsTableView.tableWidget()
        tableModel = tableWidget.model()

        def indexWidgetsPerSegment():
            widgets = {}
            for row in range(tableModel.rowCount()):
                segmentID = segmentsTableView.displayedSegmentIDs()[row]
                widgets[segmentID] = [
                    tableWidget.indexWidget(tableModel.index(row, column))
                    for column in range(tableModel.columnCount())
                    if tableWidget.indexWidget(tableModel.index(row, column)) is not None
                ]
            return widgets

        widgetsBeforeReorder = indexWidgetsPerSegment()
        self.assertEqual(sorted(widgetsBeforeReorder.keys()), sorted([firstSegmentID, secondSegmentID, thirdSegmentID]))
        self.assertTrue(all(len(widgets) > 0 for widgets in widgetsBeforeReorder.values()))

        # Move the first segment to the end
        self.inputSegmentationNode.GetSegmentation().SetSegmentIndex(firstSegmentID, 2)
        slicer.app.processEvents()
        self.assertEqual(list(segmentsTableView.displayedSegmentIDs()), [secondSegmentID, thirdSegmentID, firstSegmentID])
        self.assertEqual(indexWidgetsPerSegment(), widgetsBeforeReorder)

        # Move it back to the beginning
        self.inputSegmentationNode.GetSegmentation().SetSegmentIndex(firstSegmentID, 0)
        slicer.app.processEvents()
        self.assertEqual(list(segmentsTableView.displayedSegmentIDs()), [firstSegmentID, secondSegmentID, thirdSegmentID])
        self.assertEqual(indexWidgetsPerSegment(), widgetsBeforeReorder)

    # ------------------------------------------------------------------------------
    def compareOutputGeometry(self, orientedImageData, spacing, origin, directions):
        if orientedImageData is None:
            logging.error("Invalid input oriented image data")
            return False
        if (
            (not isinstance(spacing, list) and not isinstance(spacing, tuple))
            or (not isinstance(origin, list) and not isinstance(origin, tuple))
            or not isinstance(directions, list)
        ):
            logging.error("Invalid baseline object types - need lists")
            return False
        if (
            len(spacing) != 3
            or len(origin) != 3
            or len(directions) != 3
            or len(directions[0]) != 3
            or len(directions[1]) != 3
            or len(directions[2]) != 3
        ):
            logging.error("Baseline lists need to contain 3 elements each, the directions 3 lists of 3")
            return False

        import numpy

        tolerance = 0.0001
        actualSpacing = orientedImageData.GetSpacing()
        actualOrigin = orientedImageData.GetOrigin()
        actualDirections = [[0] * 3, [0] * 3, [0] * 3]
        orientedImageData.GetDirections(actualDirections)
        for i in [0, 1, 2]:
            if not numpy.isclose(spacing[i], actualSpacing[i], tolerance):
                logging.warning("Spacing discrepancy: " + str(spacing) + " != " + str(actualSpacing))
                return False
            if not numpy.isclose(origin[i], actualOrigin[i], tolerance):
                logging.warning("Origin discrepancy: " + str(origin) + " != " + str(actualOrigin))
                return False
            for j in [0, 1, 2]:
                if not numpy.isclose(directions[i][j], actualDirections[i][j], tolerance):
                    logging.warning("Directions discrepancy: " + str(directions) + " != " + str(actualDirections))
                    return False
        return True

    # ------------------------------------------------------------------------------
    def getForegroundVoxelCount(self, imageData):
        if imageData is None:
            logging.error("Invalid input image data")
            return False
        imageAccumulate = vtk.vtkImageAccumulate()
        imageAccumulate.SetInputData(imageData)
        imageAccumulate.SetIgnoreZero(1)
        imageAccumulate.Update()
        return imageAccumulate.GetVoxelCount()

    # ------------------------------------------------------------------------------
    def TestSection_03_qMRMLSegmentationGeometryWidget(self):
        logging.info("Test section 2: qMRMLSegmentationGeometryWidget")

        binaryLabelmapReprName = slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName()
        closedSurfaceReprName = slicer.vtkSegmentationConverter.GetClosedSurfaceRepresentationName()

        # Use MRHead and Tinypatient for testing
        import SampleData

        mrVolumeNode = SampleData.downloadSample("MRHead")
        [tinyVolumeNode, tinySegmentationNode] = SampleData.downloadSamples("TinyPatient")

        # Convert MRHead to oriented image data
        import vtkSlicerSegmentationsModuleLogicPython as vtkSlicerSegmentationsModuleLogic
        mrOrientedImageData = vtkSlicerSegmentationsModuleLogic.vtkSlicerSegmentationsModuleLogic.CreateOrientedImageDataFromVolumeNode(mrVolumeNode)
        mrOrientedImageData.UnRegister(None)

        # Create segmentation node with binary labelmap master and one segment with MRHead geometry
        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentationNode.GetSegmentation().SetSourceRepresentationName(binaryLabelmapReprName)
        geometryStr = slicer.vtkSegmentationConverter.SerializeImageGeometry(mrOrientedImageData)
        segmentationNode.GetSegmentation().SetConversionParameter(
            slicer.vtkSegmentationConverter.GetReferenceImageGeometryParameterName(), geometryStr)

        threshold = vtk.vtkImageThreshold()
        threshold.SetInputData(mrOrientedImageData)
        threshold.ThresholdByUpper(16.0)
        threshold.SetInValue(1)
        threshold.SetOutValue(0)
        threshold.SetOutputScalarType(vtk.VTK_UNSIGNED_CHAR)
        threshold.Update()
        segmentOrientedImageData = slicer.vtkOrientedImageData()
        segmentOrientedImageData.DeepCopy(threshold.GetOutput())
        mrImageToWorldMatrix = vtk.vtkMatrix4x4()
        mrOrientedImageData.GetImageToWorldMatrix(mrImageToWorldMatrix)
        segmentOrientedImageData.SetImageToWorldMatrix(mrImageToWorldMatrix)
        segment = slicer.vtkSegment()
        segment.SetName("Brain")
        segment.SetColor(0.0, 0.0, 1.0)
        segment.AddRepresentation(binaryLabelmapReprName, segmentOrientedImageData)
        segmentationNode.GetSegmentation().AddSegment(segment)

        # Create geometry widget
        geometryWidget = slicer.qMRMLSegmentationGeometryWidget()
        geometryWidget.setSegmentationNode(segmentationNode)
        geometryWidget.editEnabled = True
        geometryImageData = slicer.vtkOrientedImageData()  # To contain the output later

        # Volume source with no transforms
        geometryWidget.setSourceNode(tinyVolumeNode)
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (49, 49, 23), (248.8439, 248.2890, -123.75),
                                                   [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 92)

        # Transformed volume source
        translationTransformMatrix = vtk.vtkMatrix4x4()
        translationTransformMatrix.SetElement(0, 3, 24.5)
        translationTransformMatrix.SetElement(1, 3, 24.5)
        translationTransformMatrix.SetElement(2, 3, 11.5)
        translationTransformNode = slicer.vtkMRMLLinearTransformNode()
        translationTransformNode.SetName("TestTranslation")
        slicer.mrmlScene.AddNode(translationTransformNode)
        translationTransformNode.SetMatrixTransformToParent(translationTransformMatrix)

        tinyVolumeNode.SetAndObserveTransformNodeID(translationTransformNode.GetID())
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (49, 49, 23), (273.3439, 272.7890, -112.25),
                                                   [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 94)

        # Volume source with isotropic spacing
        tinyVolumeNode.SetAndObserveTransformNodeID(None)
        geometryWidget.setIsotropicSpacing(True)
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (23, 23, 23), (248.8439, 248.2890, -123.75),
                                                   [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 414)

        # Volume source with oversampling
        geometryWidget.setIsotropicSpacing(False)
        geometryWidget.setOversamplingFactor(2.0)
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (24.5, 24.5, 11.5), (261.0939, 260.5390, -129.5),
                                                   [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 751)
        slicer.util.delayDisplay("Volume source cases - OK")

        # Segmentation source with binary labelmap master
        geometryWidget.setOversamplingFactor(1.0)
        geometryWidget.setSourceNode(tinySegmentationNode)
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (49, 49, 23), (248.8439, 248.2890, -123.75),
                                                   [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 92)

        # Segmentation source with closed surface master
        tinySegmentationNode.GetSegmentation().SetConversionParameter("Smoothing factor", "0.0")
        self.assertTrue(tinySegmentationNode.GetSegmentation().CreateRepresentation(closedSurfaceReprName))
        tinySegmentationNode.GetSegmentation().SetSourceRepresentationName(closedSurfaceReprName)
        tinySegmentationNode.Modified()  # Trigger re-calculation of geometry (only generic Modified event is observed)
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (1, 1, 1), (-86.645, 133.929, 116.786),  # current origin of the segmentation is kept
                                                   [[0.0, 0.0, 1.0], [-1.0, 0.0, 0.0], [0.0, -1.0, 0.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 5223040)
        slicer.util.delayDisplay("Segmentation source cases - OK")

        # Model source with no transform
        shNode = slicer.vtkMRMLSubjectHierarchyNode.GetSubjectHierarchyNode(slicer.mrmlScene)
        outputFolderId = shNode.CreateFolderItem(shNode.GetSceneItemID(), "ModelsFolder")
        success = vtkSlicerSegmentationsModuleLogic.vtkSlicerSegmentationsModuleLogic.ExportVisibleSegmentsToModels(
            tinySegmentationNode, outputFolderId)
        self.assertTrue(success)
        modelNode = slicer.util.getNode("Body_Contour")
        geometryWidget.setSourceNode(modelNode)
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (1, 1, 1), (-86.645, 133.929, 116.786),  # current origin of the segmentation is kept
                                                   [[0.0, 0.0, 1.0], [-1.0, 0.0, 0.0], [0.0, -1.0, 0.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 5223040)
        slicer.util.delayDisplay("Model source - OK")

        # Transformed model source
        rotationTransform = vtk.vtkTransform()
        rotationTransform.RotateX(45)
        rotationTransformMatrix = vtk.vtkMatrix4x4()
        rotationTransform.GetMatrix(rotationTransformMatrix)
        rotationTransformNode = slicer.vtkMRMLLinearTransformNode()
        rotationTransformNode.SetName("TestRotation")
        slicer.mrmlScene.AddNode(rotationTransformNode)
        rotationTransformNode.SetMatrixTransformToParent(rotationTransformMatrix)

        modelNode.SetAndObserveTransformNodeID(rotationTransformNode.GetID())
        modelNode.Modified()
        geometryWidget.geometryImageData(geometryImageData)
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (1, 1, 1), (-86.645, 177.282, -12.122),
                                                   [[0.0, 0.0, 1.0], [-0.7071, -0.7071, 0.0], [0.7071, -0.7071, 0.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 5229164)
        slicer.util.delayDisplay("Transformed model source - OK")

        # ROI source
        roiNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsROINode", "SourceROI")
        rasDimensions = [0.0, 0.0, 0.0]
        rasCenter = [0.0, 0.0, 0.0]
        slicer.vtkMRMLSliceLogic.GetVolumeRASBox(tinyVolumeNode, rasDimensions, rasCenter)
        print(f"rasDimensions={rasDimensions}, rasCenter={rasCenter}")
        rasRadius = [x / 2.0 for x in rasDimensions]
        roiNode.SetCenter(rasCenter)
        roiNode.SetRadiusXYZ(rasRadius)
        geometryWidget.setSourceNode(roiNode)
        geometryWidget.geometryImageData(geometryImageData)
        print(f"geometryImageData: {geometryImageData}")
        self.assertTrue(self.compareOutputGeometry(geometryImageData,
                                                   (1, 1, 1), (28.344, 27.789, -20.25),
                                                   [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]))
        slicer.vtkOrientedImageDataResample.ResampleOrientedImageToReferenceOrientedImage(
            segmentOrientedImageData, geometryImageData, geometryImageData, False, True)
        self.assertEqual(self.getForegroundVoxelCount(geometryImageData), 5223040)
        slicer.util.delayDisplay("ROI source - OK")

        slicer.util.delayDisplay("Segmentation geometry widget test passed")

    # ------------------------------------------------------------------------------
    def TestSection_04_qMRMLSegmentEditorWidget(self):
        logging.info("Test section 4: qMRMLSegmentEditorWidget")

        self.segmentEditorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        self.assertIsNotNone(self.segmentEditorNode)

        self.inputSegmentationNode.SetSegmentListFilterEnabled(False)
        self.inputSegmentationNode.SetSegmentListFilterOptions("")

        displayNode = self.inputSegmentationNode.GetDisplayNode()
        self.assertIsNotNone(displayNode)

        segmentEditorWidget = slicer.qMRMLSegmentEditorWidget()
        segmentEditorWidget.setMRMLSegmentEditorNode(self.segmentEditorNode)
        segmentEditorWidget.setMRMLScene(slicer.mrmlScene)
        segmentEditorWidget.setSegmentationNode(self.inputSegmentationNode)
        segmentEditorWidget.installKeyboardShortcuts(segmentEditorWidget)
        segmentEditorWidget.setFocus(qt.Qt.OtherFocusReason)
        segmentEditorWidget.show()

        segmentIDs = self.inputSegmentationNode.GetSegmentation().GetSegmentIDs()
        firstSegmentID = segmentIDs[0]
        secondSegmentID = segmentIDs[1]
        thirdSegmentID = segmentIDs[2]

        self.segmentEditorNode.SetSelectedSegmentID(firstSegmentID)
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), firstSegmentID)
        slicer.app.processEvents()
        slicer.util.delayDisplay("First selected")

        segmentEditorWidget.selectNextSegment()
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), secondSegmentID)
        slicer.app.processEvents()
        slicer.util.delayDisplay("Next segment")

        segmentEditorWidget.selectPreviousSegment()
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), firstSegmentID)
        slicer.app.processEvents()
        slicer.util.delayDisplay("Previous segment")

        displayNode.SetSegmentVisibility(secondSegmentID, False)
        segmentEditorWidget.selectNextSegment()
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), thirdSegmentID)
        slicer.app.processEvents()
        slicer.util.delayDisplay("Next segment (with second segment hidden)")

        # Trying to go out of bounds past first segment
        segmentEditorWidget.selectPreviousSegment()  # First
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), firstSegmentID)
        segmentEditorWidget.selectPreviousSegment()  # First
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), firstSegmentID)
        segmentEditorWidget.selectPreviousSegment()  # First
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), firstSegmentID)
        slicer.app.processEvents()
        slicer.util.delayDisplay("Multiple previous segment")

        # Wrap around
        self.segmentEditorNode.SetSelectedSegmentID(thirdSegmentID)
        segmentEditorWidget.selectNextSegment()
        self.assertEqual(self.segmentEditorNode.GetSelectedSegmentID(), firstSegmentID)
        slicer.util.delayDisplay("Wrap around segments")

    # ------------------------------------------------------------------------------
    def TestSection_05_qMRMLSegmentsTableViewScrollToSelection(self):
        logging.info("Test section 5: qMRMLSegmentsTableView scroll to selection")

        # Selecting a segment must not scroll the table, but scrollToSegment() must make it visible (see issue #9562)
        manySegmentsNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        manySegmentsNode.CreateDefaultDisplayNodes()
        for segmentIndex in range(40):
            manySegmentsNode.GetSegmentation().AddEmptySegment("", f"segment_{segmentIndex}")

        segmentsTableView = slicer.qMRMLSegmentsTableView()
        segmentsTableView.setMRMLScene(slicer.mrmlScene)
        segmentsTableView.setSegmentationNode(manySegmentsNode)
        tableWidget = segmentsTableView.tableWidget()
        tableWidget.setFixedHeight(150)
        segmentsTableView.show()
        slicer.app.processEvents()

        lastSegmentID = manySegmentsNode.GetSegmentation().GetNthSegmentID(39)
        lastSegmentIndex = segmentsTableView.sortFilterProxyModel().indexFromSegmentID(lastSegmentID)
        self.assertFalse(tableWidget.viewport().rect.contains(tableWidget.visualRect(lastSegmentIndex)))

        segmentsTableView.setSelectedSegmentIDs([lastSegmentID])
        slicer.app.processEvents()
        self.assertFalse(tableWidget.viewport().rect.contains(tableWidget.visualRect(lastSegmentIndex)))

        segmentsTableView.scrollToSegment(lastSegmentID)
        slicer.app.processEvents()
        self.assertTrue(tableWidget.viewport().rect.contains(tableWidget.visualRect(lastSegmentIndex)))

        # Scrolling works when the first column (segment visibility) is hidden
        segmentsTableView.visibilityColumnVisible = False
        tableWidget.scrollToTop()
        slicer.app.processEvents()
        # Use an item in the name column (the rectangle of an item in a hidden column is empty)
        lastSegmentNameIndex = segmentsTableView.sortFilterProxyModel().indexFromSegmentID(lastSegmentID, segmentsTableView.model().nameColumn)
        self.assertFalse(tableWidget.visualRect(lastSegmentNameIndex).isEmpty())
        self.assertFalse(tableWidget.viewport().rect.contains(tableWidget.visualRect(lastSegmentNameIndex)))
        segmentsTableView.scrollToSegment(lastSegmentID)
        slicer.app.processEvents()
        self.assertTrue(tableWidget.viewport().rect.contains(tableWidget.visualRect(lastSegmentNameIndex)))
        segmentsTableView.visibilityColumnVisible = True

        slicer.util.delayDisplay("Scrolled to selected segment")

        segmentsTableView.setSegmentationNode(None)
        slicer.mrmlScene.RemoveNode(manySegmentsNode)

    # ------------------------------------------------------------------------------
    def TestSection_06_qMRMLSegmentEditorWidgetScrollToSegment(self):
        logging.info("Test section 6: qMRMLSegmentEditorWidget scroll to segment")

        # Adding a segment and selecting the previous/next segment must scroll the table (see issue #9562)
        manySegmentsNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        manySegmentsNode.CreateDefaultDisplayNodes()
        for segmentIndex in range(40):
            manySegmentsNode.GetSegmentation().AddEmptySegment("", f"segment_{segmentIndex}")
        segmentation = manySegmentsNode.GetSegmentation()

        # Adding segments in the segment editor requires a source volume and reference geometry
        sourceImageData = vtk.vtkImageData()
        sourceImageData.SetDimensions(10, 10, 10)
        sourceImageData.AllocateScalars(vtk.VTK_UNSIGNED_CHAR, 1)
        sourceVolumeNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeNode")
        sourceVolumeNode.SetAndObserveImageData(sourceImageData)
        manySegmentsNode.SetReferenceImageGeometryParameterFromVolumeNode(sourceVolumeNode)

        segmentEditorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        segmentEditorWidget = slicer.qMRMLSegmentEditorWidget()
        segmentEditorWidget.setMRMLSegmentEditorNode(segmentEditorNode)
        segmentEditorWidget.setMRMLScene(slicer.mrmlScene)
        segmentEditorWidget.setSegmentationNode(manySegmentsNode)
        segmentEditorWidget.setSourceVolumeNode(sourceVolumeNode)
        segmentsTableView = slicer.util.findChild(segmentEditorWidget, "SegmentsTableView")
        tableWidget = segmentsTableView.tableWidget()
        tableWidget.setFixedHeight(150)
        segmentEditorWidget.show()
        slicer.app.processEvents()

        def isSegmentVisible(segmentID):
            index = segmentsTableView.sortFilterProxyModel().indexFromSegmentID(segmentID)
            return tableWidget.viewport().rect.contains(tableWidget.visualRect(index))

        # Selecting a segment through the segment editor node does not scroll the table
        segmentEditorNode.SetSelectedSegmentID(segmentation.GetNthSegmentID(30))
        slicer.app.processEvents()
        self.assertFalse(isSegmentVisible(segmentation.GetNthSegmentID(30)))

        # Next segment scrolls the table
        segmentEditorWidget.selectNextSegment()
        slicer.app.processEvents()
        self.assertEqual(segmentEditorNode.GetSelectedSegmentID(), segmentation.GetNthSegmentID(31))
        self.assertTrue(isSegmentVisible(segmentation.GetNthSegmentID(31)))

        # Previous segment scrolls the table
        tableWidget.scrollToBottom()
        segmentEditorNode.SetSelectedSegmentID(segmentation.GetNthSegmentID(1))
        slicer.app.processEvents()
        self.assertFalse(isSegmentVisible(segmentation.GetNthSegmentID(1)))
        segmentEditorWidget.selectPreviousSegment()
        slicer.app.processEvents()
        self.assertEqual(segmentEditorNode.GetSelectedSegmentID(), segmentation.GetNthSegmentID(0))
        self.assertTrue(isSegmentVisible(segmentation.GetNthSegmentID(0)))

        # Previous segment scrolls the table to the current segment if there is no previous segment to select
        tableWidget.scrollToBottom()
        slicer.app.processEvents()
        self.assertFalse(isSegmentVisible(segmentation.GetNthSegmentID(0)))
        segmentEditorWidget.selectPreviousSegment()
        slicer.app.processEvents()
        self.assertEqual(segmentEditorNode.GetSelectedSegmentID(), segmentation.GetNthSegmentID(0))
        self.assertTrue(isSegmentVisible(segmentation.GetNthSegmentID(0)))

        # Adding a segment scrolls the table to the new segment (added at the end)
        tableWidget.scrollToTop()
        slicer.app.processEvents()
        addSegmentButton = slicer.util.findChild(segmentEditorWidget, "AddSegmentButton")
        self.assertTrue(addSegmentButton.enabled)
        addSegmentButton.click()
        slicer.app.processEvents()
        self.assertEqual(segmentation.GetNumberOfSegments(), 41)
        newSegmentID = segmentation.GetNthSegmentID(40)
        self.assertEqual(segmentEditorNode.GetSelectedSegmentID(), newSegmentID)
        self.assertTrue(isSegmentVisible(newSegmentID))
        slicer.util.delayDisplay("Segment editor scrolled to segment")

        segmentEditorWidget.setSegmentationNode(None)
        segmentEditorWidget.setMRMLSegmentEditorNode(None)
        slicer.mrmlScene.RemoveNode(segmentEditorNode)
        slicer.mrmlScene.RemoveNode(manySegmentsNode)
        slicer.mrmlScene.RemoveNode(sourceVolumeNode)
