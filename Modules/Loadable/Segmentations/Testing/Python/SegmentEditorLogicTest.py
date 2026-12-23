import SampleData
import numpy as np
import slicer
import vtk
import vtk.util.numpy_support

from slicer import vtkSlicerSegmentEditorLogic, vtkSlicerSegmentationsModuleLogic
from slicer.ScriptedLoadableModule import ScriptedLoadableModuleTest


class SegmentationLogicTest(ScriptedLoadableModuleTest):
    def setUp(self):
        # Configure the segmentation logic
        slicer.mrmlScene.Clear(0)

        self.logic = vtkSlicerSegmentEditorLogic()
        self.logic.SetMRMLScene(slicer.mrmlScene)
        self.logic.SetMRMLApplicationLogic(slicer.app.applicationLogic())
        self.logic.SetVerbose(True)

        # Initialize with a tiny patient and basic segment editor node
        self.segmentEditorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        self.segmentEditorNode.SetAndObserveSegmentationNode(
            slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode"),
        )
        self.tinyVolumeNode, self.tinySegmentationNode = SampleData.downloadSamples("TinyPatient")

        # Configure logic with initialized segment editor node and volume for other tests
        self.logic.SetSegmentEditorNode(self.segmentEditorNode)
        self.logic.SetSourceVolumeNode(self.tinyVolumeNode)

        assert self.segmentEditorNode.GetSourceVolumeNode() == self.tinyVolumeNode

        # Configure representation to binary label map
        assert self.logic.CanTriviallyConvertSourceRepresentationToBinaryLabelMap()
        assert self.logic.TrivialSetSourceRepresentationToBinaryLabelmap()

        # Reset default label map modifier
        assert self.logic.ResetModifierLabelmapToDefault()

    def test_with_no_segment_editor_node_is_invalid(self):
        self.logic.SetSegmentEditorNode(None)
        assert not self.logic.IsSegmentationNodeValid()

    def test_with_no_segmentation_node_is_invalid(self):
        self.segmentEditorNode.SetAndObserveSegmentationNode(None)
        assert not self.logic.IsSegmentationNodeValid()

    def test_with_segment_editor_and_segmentation_node_is_valid(self):
        assert self.logic.IsSegmentationNodeValid()

    def test_can_create_default_modifier_label_map_matching_source_volume(self):
        labelMap = self.logic.GetModifierLabelmap()
        assert labelMap
        assert labelMap.GetExtent() == self.tinyVolumeNode.GetImageData().GetExtent()

        modifierArray = vtk.util.numpy_support.vtk_to_numpy(labelMap.GetPointData().GetScalars())
        np.testing.assert_array_equal(modifierArray, np.zeros_like(modifierArray))

    def test_can_add_segments_to_segmentation_node(self):
        assert self.logic.CanAddSegments()
        status = vtkSlicerSegmentationsModuleLogic.InProgress
        self.logic.AddEmptySegment("", status)

        assert len(self.logic.GetSegmentIDs()) == 1
        segment = self.logic.GetSelectedSegment()
        assert segment
        assert vtkSlicerSegmentationsModuleLogic.GetSegmentStatus(segment) == status

    def test_added_segment_is_selected_automatically(self):
        assert not self.logic.GetCurrentSegmentID()
        self.logic.AddEmptySegment()
        segmentId = self.logic.GetCurrentSegmentID()
        assert segmentId

        self.logic.AddEmptySegment()
        assert self.logic.GetCurrentSegmentID() != segmentId

    def test_can_remove_segments_from_segmentation_node(self):
        self.logic.AddEmptySegment()
        self.logic.AddEmptySegment()

        currentID = self.logic.GetCurrentSegmentID()
        assert currentID

        assert self.logic.CanRemoveSegments()
        self.logic.RemoveSelectedSegment()

        assert len(self.logic.GetSegmentIDs()) == 1
        assert currentID not in self.logic.GetSegmentIDs()

    def test_on_remove_selects_next_if_valid(self):
        firstId = self.logic.AddEmptySegment()
        secondId = self.logic.AddEmptySegment()
        self.logic.SetCurrentSegmentID(firstId)
        assert self.logic.RemoveSelectedSegment() == secondId

    def test_on_remove_selects_previous_if_next_not_valid(self):
        firstId = self.logic.AddEmptySegment()
        secondId = self.logic.AddEmptySegment()
        self.logic.SetCurrentSegmentID(secondId)
        assert self.logic.RemoveSelectedSegment() == firstId

    def test_can_undo_redo_changes_to_segmentation_node(self):
        assert self.logic.GetMaximumNumberOfUndoStates() > 0
        self.logic.AddEmptySegment()
        self.logic.AddEmptySegment()

        assert self.logic.CanUndo()
        self.logic.Undo()
        assert len(self.logic.GetSegmentIDs()) == 1

        assert self.logic.CanRedo()
        self.logic.Redo()
        assert len(self.logic.GetSegmentIDs()) == 2

    def test_can_apply_modifier_labelmap_changes_to_segmentation(self):
        # Add one segment
        self.logic.AddEmptySegment()

        # Modify the added segment using a label map
        labelMap = self.logic.GetModifierLabelmap()
        arrayShape = tuple(reversed(labelMap.GetDimensions()))
        expArray = vtk.util.numpy_support.vtk_to_numpy(labelMap.GetPointData().GetScalars()).reshape(arrayShape)
        expArray[0, 0, 0] = 1
        expArray[-1, -1, -1] = 1

        segmentId = self.logic.GetCurrentSegmentID()
        self.logic.ModifySegmentByLabelmap(
            self.logic.GetSegmentationNode(),
            segmentId,
            labelMap,
            vtkSlicerSegmentEditorLogic.ModificationModeAdd,
            labelMap.GetExtent(),
            True,
            False,
        )

        # Assert the modifications have been taken into account
        segmentArray = slicer.util.arrayFromSegmentInternalBinaryLabelmap(self.logic.GetSegmentationNode(), segmentId)
        np.testing.assert_array_equal(segmentArray, expArray)

    def test_bypass_masking_ignores_editable_intensity_range(self):
        # Fill the whole modifier labelmap
        labelMap = self.logic.GetModifierLabelmap()
        modifierArray = vtk.util.numpy_support.vtk_to_numpy(labelMap.GetPointData().GetScalars())
        modifierArray[:] = 1
        labelMap.Modified()

        # Editable intensity range that no voxel of the source volume falls in
        maxIntensity = float(slicer.util.arrayFromVolume(self.tinyVolumeNode).max())
        self.segmentEditorNode.SetSourceVolumeIntensityMask(True)
        self.segmentEditorNode.SetSourceVolumeIntensityMaskRange(maxIntensity + 1, maxIntensity + 2)

        # Without bypass the intensity range masks out everything, with bypass all voxels are added
        for bypassMasking, expectedVoxelCount in ((False, 0), (True, modifierArray.size)):
            self.logic.AddEmptySegment()
            segmentId = self.logic.GetCurrentSegmentID()
            self.logic.ModifySegmentByLabelmap(
                self.logic.GetSegmentationNode(),
                segmentId,
                labelMap,
                vtkSlicerSegmentEditorLogic.ModificationModeAdd,
                labelMap.GetExtent(),
                True,
                bypassMasking,
            )
            segmentArray = slicer.util.arrayFromSegmentBinaryLabelmap(self.logic.GetSegmentationNode(), segmentId, self.tinyVolumeNode)
            assert np.count_nonzero(segmentArray) == expectedVoxelCount

    def test_modify_segment_by_labelmap_sub_extent_and_fallbacks(self):
        node = self.logic.GetSegmentationNode()
        image = self.logic.GetModifierLabelmap()
        shape = tuple(reversed(image.GetDimensions()))
        assert min(shape) >= 4
        brush = vtk.util.numpy_support.vtk_to_numpy(image.GetPointData().GetScalars()).reshape(shape)
        x, xmax, y, ymax, z, zmax = image.GetExtent()
        region = [x + 1, x + 2, y + 1, y + 2, z + 1, z + 2]
        modes = vtkSlicerSegmentEditorLogic

        def apply(segmentId, mode, extent):
            image.Modified()
            self.logic.ModifySegmentByLabelmap(node, segmentId, image, mode, extent, True, False)

        def check(segmentId, expected):
            actual = slicer.util.arrayFromSegmentBinaryLabelmap(node, segmentId, self.tinyVolumeNode)
            np.testing.assert_array_equal(actual, expected)

        def addSegment(first, second):
            segmentId = self.logic.AddEmptySegment()
            brush.fill(0)
            brush[first] = brush[second] = 1
            apply(segmentId, modes.ModificationModeAdd, image.GetExtent())
            return segmentId, brush.copy()

        # Two segments on a shared layer, with a third overlapping the first.
        visible, visibleMask = addSegment((0, 0, 0), (1, 1, 1))
        hidden, hiddenMask = addSegment((-1, -1, -1), (1, 1, 2))
        self.segmentEditorNode.SetOverwriteMode(slicer.vtkMRMLSegmentEditorNode.OverwriteNone)
        target, targetMask = addSegment((0, 0, 0), (1, 1, 1))
        segmentation = node.GetSegmentation()
        name = slicer.vtkSegmentationConverter.GetSegmentationBinaryLabelmapRepresentationName()
        shared = segmentation.GetSegment(visible).GetRepresentation(name)
        assert segmentation.GetSegment(hidden).GetRepresentation(name) == shared
        assert segmentation.GetSegment(target).GetRepresentation(name) != shared

        # All voxels are marked, but only the requested region should change.
        brush.fill(1)
        apply(target, modes.ModificationModeRemove, region)
        targetMask[1, 1, 1] = 0
        check(target, targetMask)

        node.CreateDefaultDisplayNodes()
        node.GetDisplayNode().SetSegmentVisibility(hidden, False)
        self.segmentEditorNode.SetOverwriteMode(slicer.vtkMRMLSegmentEditorNode.OverwriteVisibleSegments)
        apply(target, modes.ModificationModeAdd, region)
        targetMask[1:3, 1:3, 1:3] = 1
        visibleMask[1, 1, 1] = 0
        check(target, targetMask)
        check(visible, visibleMask)
        check(hidden, hiddenMask)

        apply(target, modes.ModificationModeRemoveAll, region)
        targetMask[1:3, 1:3, 1:3] = 0
        hiddenMask[1, 1, 2] = 0
        check(target, targetMask)
        check(visible, visibleMask)
        check(hidden, hiddenMask)

        # Both an extent enclosing the whole image and an invalid extent use the full input.
        apply(target, modes.ModificationModeRemove, [x - 1, xmax + 1, y, ymax, z, zmax])
        check(target, np.zeros_like(targetMask))
        check(visible, visibleMask)
        check(hidden, hiddenMask)
        apply(target, modes.ModificationModeRemoveAll, [0, -1, 0, -1, 0, -1])
        for segmentId in (target, visible, hidden):
            check(segmentId, np.zeros_like(targetMask))
