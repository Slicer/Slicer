import os
import shutil

import slicer
import vtk
from slicer.ScriptedLoadableModule import *


#
# SequencesSelfTest
#


class SequencesSelfTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "SequencesSelfTest"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["Sequences"]
        self.parent.contributors = ["Andras Lasso (PerkLab, Queen's)"]
        self.parent.helpText = """This is a self test for Sequences related node and widgets."""
        parent.acknowledgementText = """This file was originally developed by Andras Lasso, PerkLab, Queen's University
            and was funded in part by NIH 1R01HL153166-01 (Computer Modeling of the Tricuspid Valve in Hypoplastic Left Heart Syndrome)"""


#
# SequencesSelfTestWidget
#


class SequencesSelfTestWidget(ScriptedLoadableModuleWidget):
    def setup(self):
        ScriptedLoadableModuleWidget.setup(self)


#
# SequencesSelfTestLogic
#


class SequencesSelfTestLogic(ScriptedLoadableModuleLogic):
    """This class should implement all the actual
    computation done by your module.  The interface
    should be such that other python code can import
    this class and make use of the functionality without
    requiring an instance of the Widget
    """

    def __init__(self):
        pass


class SequencesSelfTestTest(ScriptedLoadableModuleTest):
    """This is the test case for your scripted module."""

    def setUp(self):
        """Do whatever is needed to reset the state - typically a scene clear will be enough."""
        slicer.mrmlScene.Clear(0)

    def runTest(self):
        """Run as few or as many tests as needed here."""
        self.setUp()
        self.test_SequencesSelfTest_FullTest1()

    # ------------------------------------------------------------------------------
    def test_SequencesSelfTest_FullTest1(self):
        # Check for Sequences module
        self.assertTrue(slicer.modules.sequences)

        self.section_SetupPathsAndNames()
        self.section_ReplaySavedSequence()
        self.section_SaveVolumeSequence("scalar")
        self.section_SaveVolumeSequence("label")
        self.section_LoadNiftiVolumeSequence()
        self.section_LoadLeftHandedVolumeSequence()
        self.section_LoadMultiFrameImagesAsSequence()
        self.section_SynchronizedNodesTable()
        self.delayDisplay("Test passed")

    # ------------------------------------------------------------------------------
    def section_SetupPathsAndNames(self):
        # Set constants
        self.sequencesSelfTestDir = slicer.app.temporaryPath + "/SequencesSelfTest"
        print("Test directory: " + self.sequencesSelfTestDir)
        if not os.access(self.sequencesSelfTestDir, os.F_OK):
            os.mkdir(self.sequencesSelfTestDir)
        self.assertTrue(os.access(self.sequencesSelfTestDir, os.F_OK))

    # ------------------------------------------------------------------------------
    def _createSavedSceneFolder(self, savedSceneDir):
        if not os.access(savedSceneDir, os.F_OK):
            os.mkdir(savedSceneDir)
        self.assertTrue(os.access(savedSceneDir, os.F_OK))

    # ------------------------------------------------------------------------------
    def _clearSavedSceneFolder(self, savedSceneDir):
        # Clear the output savedScene folder
        for sceneFiles in ["SequencesSelfTest.mrml", "Data/CTPCardioSeq.seq.nrrd", "Data/CTPCardioSeq.nrrd", "Data"]:
            try:
                os.remove(os.path.join(savedSceneDir, sceneFiles))
            except OSError:
                pass
        shutil.rmtree(savedSceneDir, True)

    # ------------------------------------------------------------------------------
    def _saveAndLoadScene(self):
        # Test saving and loading of sequence
        savedSceneDir = os.path.join(self.sequencesSelfTestDir, "savedscene")
        self._clearSavedSceneFolder(savedSceneDir)
        self._createSavedSceneFolder(savedSceneDir)

        self.delayDisplay("Test saving of sequence")
        self.assertTrue(slicer.app.applicationLogic().SaveSceneToSlicerDataBundleDirectory(savedSceneDir, None))

        self.delayDisplay("Test loading of sequence")
        slicer.mrmlScene.Clear(0)
        slicer.util.loadScene(os.path.join(savedSceneDir, "savedscene.mrml"))

        # Remove temporary folder to not pollute the file system
        self._clearSavedSceneFolder(savedSceneDir)

    # ------------------------------------------------------------------------------
    def section_ReplaySavedSequence(self):

        def checkSequenceItems(browserNode, sequenceNode):
            volumeNode = browserNode.GetProxyNode(sequenceNode)

            # Check voxel values of item number 5
            browserNode.SetSelectedItemNumber(5)
            voxelArray = slicer.util.arrayFromVolume(volumeNode)
            self.assertAlmostEqual(voxelArray.mean(), -886.678, delta=0.1)

            # Check voxel values of item number 15
            browserNode.SetSelectedItemNumber(15)
            voxelArray = slicer.util.arrayFromVolume(volumeNode)
            self.assertAlmostEqual(voxelArray.mean(), -898.4033, delta=0.1)

        self.delayDisplay("Load sequence data")

        # Get a sequence node
        import SampleData
        sequenceNode = SampleData.SampleDataLogic().downloadSample("CTPCardioSeq")

        # Find corresponding sequence browser node
        browserNode = slicer.modules.sequences.logic().GetFirstBrowserNodeForSequenceNode(sequenceNode)

        # Check sequence information
        self.assertEqual(browserNode.GetNumberOfItems(), 26)
        self.assertEqual(browserNode.GetMasterSequenceNode().GetIndexName(), "frame")
        volumeNode = browserNode.GetProxyNode(sequenceNode)
        self.assertIsNotNone(volumeNode)

        self.delayDisplay("Test browsing of sequence")
        checkSequenceItems(browserNode, sequenceNode)

        # Set selected item, to be tested later after loading the scene
        lastSelectedItem = 12
        browserNode.SetSelectedItemNumber(lastSelectedItem)

        # Save scene, clear scene, load scene from saved file
        self._saveAndLoadScene()

        # Test selected item index
        self.assertEqual(browserNode.GetSelectedItemNumber(), lastSelectedItem)

        self.delayDisplay("Test browsing of loaded sequence")
        browserNode = slicer.util.getFirstNodeByClassByName("vtkMRMLSequenceBrowserNode", "CTPCardioSeq browser")
        self.assertIsNotNone(browserNode)
        sequenceNode = slicer.util.getFirstNodeByClassByName("vtkMRMLSequenceNode", "CTPCardioSeq")
        self.assertIsNotNone(sequenceNode)
        checkSequenceItems(browserNode, sequenceNode)

    # ------------------------------------------------------------------------------
    def section_SaveVolumeSequence(self, volumeType):

        import numpy as np
        randomGenerator = np.random.default_rng(12345)

        # Test saving and loading of sequence with volume type "scalar" or "label"
        slicer.mrmlScene.Clear(0)

        # Create a sequence with 5 volumes
        numberOfItems = 5
        sequenceNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSequenceNode", "sequence example") #Create sequence node
        for i in range(numberOfItems):
            if volumeType == "scalar":
                # Create small sample with 4 categories
                voxelArray = randomGenerator.integers(low=0, high=200, size=(25,25,25), dtype=np.int16)
                volumeNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeNode", f"volume_{i}")
            elif volumeType == "label":
                # Create small sample with 4 categories
                voxelArray = randomGenerator.integers(low=0, high=4, size=(5,5,5), dtype=np.uint8)
                volumeNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLabelMapVolumeNode", f"labelmap_{i}")
            else:
                raise ValueError("Unknown volume type " + volumeType)
            slicer.util.updateVolumeFromArray(volumeNode, voxelArray)
            # Add labelmap to sequence
            sequenceNode.SetDataNodeAtValue(volumeNode, str(i))

        # Create sequence browser
        browserNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSequenceBrowserNode", "browser example")
        browserNode.SetAndObserveMasterSequenceNodeID(sequenceNode.GetID())

        # Show proxy node
        if volumeType == "scalar":
            slicer.util.setSliceViewerLayers(background=browserNode.GetProxyNode(sequenceNode))
        elif volumeType == "label":
            slicer.util.setSliceViewerLayers(label=browserNode.GetProxyNode(sequenceNode))
        slicer.modules.sequences.toolBar().setActiveBrowserNode(browserNode)
        slicer.modules.sequences.setToolBarVisible(True)

        # Save scene, clear scene, load scene from saved file
        self._saveAndLoadScene()

        # Test selected item index
        self.delayDisplay("Test browsing of loaded sequence")
        browserNode = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLSequenceBrowserNode")
        self.assertIsNotNone(browserNode)
        sequenceNode = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLSequenceNode")
        self.assertIsNotNone(sequenceNode)
        volumeNode = browserNode.GetProxyNode(sequenceNode)

        if volumeType == "scalar":
            self.assertEqual(volumeNode.GetClassName(), "vtkMRMLScalarVolumeNode")
        elif volumeType == "label":
            self.assertEqual(volumeNode.GetClassName(), "vtkMRMLLabelMapVolumeNode")

        self.delayDisplay("Test passed for volume type " + volumeType)

    # ------------------------------------------------------------------------------
    def section_LoadNiftiVolumeSequence(self):
        import numpy as np
        import SimpleITK as sitk

        self.delayDisplay("Test loading of 4D NIfTI file as volume sequence")
        slicer.mrmlScene.Clear(0)

        # Create 4D image from oriented 3D frames
        numberOfFrames = 4
        randomGenerator = np.random.default_rng(12345)
        frames = []
        for frameIndex in range(numberOfFrames):
            frame = sitk.GetImageFromArray(randomGenerator.integers(low=0, high=1000, size=(6, 7, 8), dtype=np.int16))
            frame.SetSpacing([0.8, 1.2, 2.5])
            frame.SetOrigin([10.0, -20.0, 5.0])
            frame.SetDirection([0.0, 1.0, 0.0, -1.0, 0.0, 0.0, 0.0, 0.0, 1.0])
            frames.append(frame)
        sequenceFilePath = os.path.join(self.sequencesSelfTestDir, "NiftiSequence.nii.gz")
        sitk.WriteImage(sitk.JoinSeries(frames), sequenceFilePath)
        frameFilePath = os.path.join(self.sequencesSelfTestDir, "NiftiFrame.nii.gz")
        sitk.WriteImage(frames[2], frameFilePath)

        # 4D NIfTI file is recognized as sequence, 3D NIfTI file is not
        ioManager = slicer.app.coreIOManager()
        self.assertEqual(ioManager.fileType(sequenceFilePath), "SequenceFile")
        self.assertNotEqual(ioManager.fileType(frameFilePath), "SequenceFile")

        sequenceNode = slicer.util.loadSequence(sequenceFilePath)
        self.assertIsNotNone(sequenceNode)
        self.assertEqual(sequenceNode.GetName(), "NiftiSequence")
        self.assertEqual(sequenceNode.GetNumberOfDataNodes(), numberOfFrames)
        for frameIndex in range(numberOfFrames):
            itemVolumeNode = sequenceNode.GetNthDataNode(frameIndex)
            np.testing.assert_array_equal(slicer.util.arrayFromVolume(itemVolumeNode), sitk.GetArrayFromImage(frames[frameIndex]))

        # Geometry of a sequence item is the same as the geometry of the 3D volume loaded from file
        frameVolumeNode = slicer.util.loadVolume(frameFilePath)
        itemVolumeNode = sequenceNode.GetNthDataNode(2)
        np.testing.assert_array_equal(slicer.util.arrayFromVolume(itemVolumeNode), slicer.util.arrayFromVolume(frameVolumeNode))
        frameIjkToRas = vtk.vtkMatrix4x4()
        frameVolumeNode.GetIJKToRASMatrix(frameIjkToRas)
        itemIjkToRas = vtk.vtkMatrix4x4()
        itemVolumeNode.GetIJKToRASMatrix(itemIjkToRas)
        np.testing.assert_allclose(slicer.util.arrayFromVTKMatrix(itemIjkToRas), slicer.util.arrayFromVTKMatrix(frameIjkToRas), atol=1e-4)

        # Save as NIfTI file and load it again
        self.assertIn("Volume Sequence (.nii.gz)", ioManager.fileWriterExtensions(sequenceNode))
        savedFilePath = os.path.join(self.sequencesSelfTestDir, "NiftiSequenceSaved.nii")
        self.assertTrue(slicer.util.saveNode(sequenceNode, savedFilePath))
        savedSequenceNode = slicer.util.loadSequence(savedFilePath)
        self.assertEqual(savedSequenceNode.GetNumberOfDataNodes(), numberOfFrames)
        self.assertEqual(savedSequenceNode.GetIndexName(), sequenceNode.GetIndexName())
        self.assertEqual(savedSequenceNode.GetIndexUnit(), sequenceNode.GetIndexUnit())
        for frameIndex in range(numberOfFrames):
            self.assertEqual(savedSequenceNode.GetNthIndexValue(frameIndex), sequenceNode.GetNthIndexValue(frameIndex))
            np.testing.assert_array_equal(
                slicer.util.arrayFromVolume(savedSequenceNode.GetNthDataNode(frameIndex)),
                slicer.util.arrayFromVolume(sequenceNode.GetNthDataNode(frameIndex)))

        self.delayDisplay("Test passed for loading 4D NIfTI file")

    # ------------------------------------------------------------------------------
    def section_LoadLeftHandedVolumeSequence(self):
        import numpy as np
        import SampleData
        import SimpleITK as sitk

        self.delayDisplay("Test loading of volume sequence stored with left-handed IJK coordinate system")
        slicer.mrmlScene.Clear(0)

        # Cardiac cine MRI, stored using left-handed IJK coordinate system
        downloadedFilePaths = SampleData.downloadFromURL(
            fileNames="hfpef_cine_3dt.nii.gz",
            uris=slicer.util.TESTING_DATA_URL + "SHA256/d900b2df26380c498bac9bc329c48ecc1609a198219152dea8a71014fa9cc328",
            checksums="SHA256:d900b2df26380c498bac9bc329c48ecc1609a198219152dea8a71014fa9cc328",
            loadFiles=False)
        self.assertEqual(len(downloadedFilePaths), 1, "Failed to download hfpef_cine_3dt.nii.gz")
        sequenceFilePath = downloadedFilePaths[0]
        numberOfFrames = 15
        testedFrameIndex = 5

        # Save a frame as a 3D volume, to compare loading of a volume sequence item with loading of a scalar volume
        image = sitk.ReadImage(sequenceFilePath)
        frameSize = list(image.GetSize())
        frameSize[3] = 0
        frameFilePath = os.path.join(self.sequencesSelfTestDir, "LeftHandedFrame.nii.gz")
        sitk.WriteImage(sitk.Extract(image, frameSize, [0, 0, 0, testedFrameIndex]), frameFilePath)

        def ijkToRasArray(volumeNode):
            ijkToRas = vtk.vtkMatrix4x4()
            volumeNode.GetIJKToRASMatrix(ijkToRas)
            return slicer.util.arrayFromVTKMatrix(ijkToRas)

        def isRightHanded(volumeNode):
            ijkToRas = vtk.vtkMatrix4x4()
            volumeNode.GetIJKToRASMatrix(ijkToRas)
            return slicer.vtkMRMLVolumeNode.IsIJKCoordinateSystemRightHanded(ijkToRas)

        # By default, the IJK coordinate system of the volumes is made right-handed, the same way as for scalar volumes
        sequenceNode = slicer.util.loadSequence(sequenceFilePath)
        self.assertTrue(sequenceNode.GetStorageNode().GetForceRightHandedIJKCoordinateSystem())
        self.assertEqual(sequenceNode.GetNumberOfDataNodes(), numberOfFrames)
        for frameIndex in range(numberOfFrames):
            self.assertTrue(isRightHanded(sequenceNode.GetNthDataNode(frameIndex)))
        itemVolumeNode = sequenceNode.GetNthDataNode(testedFrameIndex)
        frameVolumeNode = slicer.util.loadVolume(frameFilePath)
        self.assertTrue(isRightHanded(frameVolumeNode))
        normalizedVoxels = slicer.util.arrayFromVolume(itemVolumeNode).copy()
        normalizedIjkToRas = ijkToRasArray(itemVolumeNode)
        np.testing.assert_array_equal(normalizedVoxels, slicer.util.arrayFromVolume(frameVolumeNode))
        np.testing.assert_allclose(normalizedIjkToRas, ijkToRasArray(frameVolumeNode), atol=1e-3)

        # Normalization can be disabled the same way as for scalar volumes: by disabling it in the default storage node
        slicer.mrmlScene.Clear(0)
        leftHandedSequenceFilePath = os.path.join(self.sequencesSelfTestDir, "LeftHandedSequence.seq.nrrd")
        originalDefaultStorageNodes = {}
        for storageNodeClassName in ["vtkMRMLVolumeSequenceStorageNode", "vtkMRMLVolumeArchetypeStorageNode"]:
            originalDefaultStorageNodes[storageNodeClassName] = slicer.mrmlScene.GetDefaultNodeByClass(storageNodeClassName)
            defaultStorageNode = getattr(slicer, storageNodeClassName)()
            if originalDefaultStorageNodes[storageNodeClassName]:
                defaultStorageNode.Copy(originalDefaultStorageNodes[storageNodeClassName])
            defaultStorageNode.SetForceRightHandedIJKCoordinateSystem(False)
            slicer.mrmlScene.AddDefaultNode(defaultStorageNode)
        try:
            leftHandedSequenceNode = slicer.util.loadSequence(sequenceFilePath)
            self.assertFalse(leftHandedSequenceNode.GetStorageNode().GetForceRightHandedIJKCoordinateSystem())
            self.assertEqual(leftHandedSequenceNode.GetNumberOfDataNodes(), numberOfFrames)
            for frameIndex in range(numberOfFrames):
                self.assertFalse(isRightHanded(leftHandedSequenceNode.GetNthDataNode(frameIndex)))
            leftHandedItemVolumeNode = leftHandedSequenceNode.GetNthDataNode(testedFrameIndex)
            leftHandedFrameVolumeNode = slicer.util.loadVolume(frameFilePath)
            self.assertFalse(isRightHanded(leftHandedFrameVolumeNode))
            np.testing.assert_array_equal(slicer.util.arrayFromVolume(leftHandedItemVolumeNode), slicer.util.arrayFromVolume(leftHandedFrameVolumeNode))
            np.testing.assert_allclose(ijkToRasArray(leftHandedItemVolumeNode), ijkToRasArray(leftHandedFrameVolumeNode), atol=1e-3)
            # Normalization flips the volume along the K axis (first axis of the voxel array)
            np.testing.assert_array_equal(normalizedVoxels, np.flip(slicer.util.arrayFromVolume(leftHandedItemVolumeNode), axis=0))

            # Save the left-handed volume sequence in NRRD file format
            self.assertTrue(slicer.util.saveNode(leftHandedSequenceNode, leftHandedSequenceFilePath))
        finally:
            # Restore default storage nodes
            for storageNodeClassName, originalDefaultStorageNode in originalDefaultStorageNodes.items():
                slicer.mrmlScene.AddDefaultNode(originalDefaultStorageNode if originalDefaultStorageNode else getattr(slicer, storageNodeClassName)())

        # Volume sequence loaded from left-handed NRRD file is normalized, too
        slicer.mrmlScene.Clear(0)
        nrrdSequenceNode = slicer.util.loadSequence(leftHandedSequenceFilePath)
        self.assertEqual(nrrdSequenceNode.GetNumberOfDataNodes(), numberOfFrames)
        for frameIndex in range(numberOfFrames):
            self.assertTrue(isRightHanded(nrrdSequenceNode.GetNthDataNode(frameIndex)))
        nrrdItemVolumeNode = nrrdSequenceNode.GetNthDataNode(testedFrameIndex)
        np.testing.assert_array_equal(slicer.util.arrayFromVolume(nrrdItemVolumeNode), normalizedVoxels)
        np.testing.assert_allclose(ijkToRasArray(nrrdItemVolumeNode), normalizedIjkToRas, atol=1e-4)

        # Same image, stored in NRRD file using left-handed IJK coordinate system
        slicer.mrmlScene.Clear(0)
        downloadedFilePaths = SampleData.downloadFromURL(
            fileNames="hfpef_cine_3dt.seq.nrrd",
            uris=slicer.util.TESTING_DATA_URL + "SHA256/d6be9561fb5cb6a311539d95f6e6baed4e0400fa1700d650c4220bef9ae9f434",
            checksums="SHA256:d6be9561fb5cb6a311539d95f6e6baed4e0400fa1700d650c4220bef9ae9f434",
            loadFiles=False)
        self.assertEqual(len(downloadedFilePaths), 1, "Failed to download hfpef_cine_3dt.seq.nrrd")
        downloadedNrrdFilePath = downloadedFilePaths[0]
        downloadedNrrdSequenceNode = slicer.util.loadSequence(downloadedNrrdFilePath)
        self.assertEqual(downloadedNrrdSequenceNode.GetNumberOfDataNodes(), numberOfFrames)
        for frameIndex in range(numberOfFrames):
            self.assertTrue(isRightHanded(downloadedNrrdSequenceNode.GetNthDataNode(frameIndex)))
        downloadedNrrdItemVolumeNode = downloadedNrrdSequenceNode.GetNthDataNode(testedFrameIndex)
        np.testing.assert_array_equal(slicer.util.arrayFromVolume(downloadedNrrdItemVolumeNode), normalizedVoxels)
        # NIfTI file stores image geometry with float precision
        np.testing.assert_allclose(ijkToRasArray(downloadedNrrdItemVolumeNode), normalizedIjkToRas, atol=1e-3)

        self.delayDisplay("Test passed for loading volume sequence with left-handed IJK coordinate system")

    # ------------------------------------------------------------------------------
    def section_LoadMultiFrameImagesAsSequence(self):
        import numpy as np
        import SimpleITK as sitk

        self.delayDisplay("Test that 4D images, which cannot be loaded as volumes, are loaded as sequences by default")
        slicer.mrmlScene.Clear(0)
        ioManager = slicer.app.coreIOManager()

        numberOfFrames = 3
        voxels = np.arange(numberOfFrames * 4 * 5 * 6, dtype=np.int16).reshape(numberOfFrames, 4, 5, 6)  # frame, K, J, I
        frames = [sitk.GetImageFromArray(voxels[frameIndex]) for frameIndex in range(numberOfFrames)]

        # 4D NRRD file without "list" axis (all axes are "domain" kind)
        nrrdFilePath = os.path.join(self.sequencesSelfTestDir, "MultiFrameDomainAxes.nrrd")
        with open(nrrdFilePath, "wb") as nrrdFile:
            nrrdFile.write(b"NRRD0004\ntype: short\ndimension: 4\nsizes: 6 5 4 3\nkinds: domain domain domain domain\nendian: little\nencoding: raw\n\n")
            nrrdFile.write(voxels.astype("<i2").tobytes())

        # 4D NIfTI images (NIfTI files do not store axis kinds)
        multiFrameFilePaths = [nrrdFilePath]
        fileExtensions = [".nii", ".nii.gz"]
        for fileExtension in fileExtensions:
            filePath = os.path.join(self.sequencesSelfTestDir, "MultiFrame" + fileExtension)
            sitk.WriteImage(sitk.JoinSeries(frames), filePath)
            multiFrameFilePaths.append(filePath)

        for filePath in multiFrameFilePaths:
            self.assertEqual(ioManager.fileType(filePath), "SequenceFile", filePath)
            sequenceNode = slicer.util.loadSequence(filePath)
            self.assertIsNotNone(sequenceNode, filePath)
            self.assertEqual(sequenceNode.GetNumberOfDataNodes(), numberOfFrames, filePath)
            for frameIndex in range(numberOfFrames):
                np.testing.assert_array_equal(slicer.util.arrayFromVolume(sequenceNode.GetNthDataNode(frameIndex)), voxels[frameIndex], err_msg=filePath)

        # 3D images are not loaded as sequences by default
        for fileExtension in fileExtensions:
            filePath = os.path.join(self.sequencesSelfTestDir, "SingleFrame" + fileExtension)
            sitk.WriteImage(frames[0], filePath)
            self.assertNotEqual(ioManager.fileType(filePath), "SequenceFile", filePath)

        self.delayDisplay("Test passed for loading 4D images as sequences")

    # ------------------------------------------------------------------------------
    def section_SynchronizedNodesTable(self):
        """Test that the synchronized nodes table of the Sequences module is always up-to-date."""

        self.delayDisplay("Test synchronized nodes table")

        # Columns of the synchronized nodes table
        nameColumn = 0
        proxyColumn = 1
        playbackColumn = 2
        recordingColumn = 3
        overwriteProxyNameColumn = 4
        saveChangesColumn = 5

        slicer.mrmlScene.Clear(0)
        sequencesLogic = slicer.modules.sequences.logic()
        originalModuleName = slicer.util.selectedModule()

        def createSequence(name, numberOfItems=5):
            sequenceNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSequenceNode", name)
            for itemIndex in range(numberOfItems):
                transformNode = slicer.vtkMRMLLinearTransformNode()
                sequenceNode.SetDataNodeAtValue(transformNode, str(itemIndex))
            return sequenceNode

        browserNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSequenceBrowserNode", "TableTestBrowser")
        sequenceNodes = [createSequence("TableTestSequence1"), createSequence("TableTestSequence2")]
        for sequenceNode in sequenceNodes:
            sequencesLogic.AddSynchronizedNode(sequenceNode, None, browserNode)

        slicer.util.selectModule("Sequences")
        sequencesWidget = slicer.modules.sequences.widgetRepresentation()
        sequencesWidget.setActiveBrowserNode(browserNode)
        table = slicer.util.findChild(sequencesWidget, "tableWidget_SynchronizedSequenceNodes")

        def checkTable(description):
            slicer.app.processEvents()
            synchronizedNodes = vtk.vtkCollection()
            browserNode.GetSynchronizedSequenceNodes(synchronizedNodes, True)
            self.assertEqual(table.rowCount, synchronizedNodes.GetNumberOfItems(), description)
            for row in range(table.rowCount):
                sequenceNode = synchronizedNodes.GetItemAsObject(row)
                rowDescription = f"{description} (row {row})"
                self.assertEqual(table.item(row, nameColumn).text(), sequenceNode.GetName(), rowDescription)
                proxyNodeSelector = table.cellWidget(row, proxyColumn)
                self.assertEqual(proxyNodeSelector.property("MRMLNodeID"), sequenceNode.GetID(), rowDescription)
                self.assertEqual(proxyNodeSelector.currentNode(), browserNode.GetProxyNode(sequenceNode), rowDescription)
                self.assertEqual(table.cellWidget(row, playbackColumn).checked, browserNode.GetPlayback(sequenceNode), rowDescription)
                self.assertEqual(table.cellWidget(row, recordingColumn).checked, browserNode.GetRecording(sequenceNode), rowDescription)
                self.assertEqual(table.cellWidget(row, overwriteProxyNameColumn).checked, browserNode.GetOverwriteProxyName(sequenceNode), rowDescription)
                self.assertEqual(table.cellWidget(row, saveChangesColumn).checked, browserNode.GetSaveChanges(sequenceNode), rowDescription)

        checkTable("after browser node is selected")
        self.assertEqual(table.rowCount, 2)

        # Changes while the module is shown
        sequenceNodes[1].SetName("TableTestSequence2Renamed")
        checkTable("after sequence node is renamed")
        browserNode.SetPlayback(sequenceNodes[1], False)
        browserNode.SetRecording(sequenceNodes[0], True)
        browserNode.SetOverwriteProxyName(sequenceNodes[0], True)
        browserNode.SetSaveChanges(sequenceNodes[1], True)
        checkTable("after sequence node properties are changed")
        browserNode.SetPlayback(sequenceNodes[1], True)
        replacementProxyNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLinearTransformNode", "TableTestReplacementProxy")
        sequencesLogic.AddSynchronizedNode(sequenceNodes[1], replacementProxyNode, browserNode)
        checkTable("after proxy node is changed")

        # Changes during replay and recording. Rows must not be recreated when only their content is changed
        # (it would be slow, and selection and keyboard focus in the table would be lost).
        for row in range(table.rowCount):
            table.cellWidget(row, proxyColumn).setProperty("SequencesSelfTestRowIndex", row)
        browserNode.SetPlaybackActive(True)
        browserNode.SelectNextItem()
        sequenceNodes[0].SetName("TableTestSequence1RenamedDuringReplay")
        browserNode.SetSaveChanges(sequenceNodes[0], True)
        checkTable("during replay")
        browserNode.SetPlaybackActive(False)
        browserNode.SetRecordingSamplingMode(slicer.vtkMRMLSequenceBrowserNode.SamplingAll)  # record all changes
        browserNode.SetRecordingActive(True)
        recordedProxyNode = browserNode.GetProxyNode(sequenceNodes[0])
        matrix = vtk.vtkMatrix4x4()
        matrix.SetElement(0, 3, 10.0)
        recordedProxyNode.SetMatrixTransformToParent(matrix)
        sequenceNodes[1].SetName("TableTestSequence2RenamedDuringRecording")
        checkTable("during recording")
        browserNode.SetRecordingActive(False)
        # Record a single item
        numberOfItemsBeforeRecording = sequenceNodes[0].GetNumberOfDataNodes()
        browserNode.SaveProxyNodesState()
        self.assertEqual(sequenceNodes[0].GetNumberOfDataNodes(), numberOfItemsBeforeRecording + 1)
        checkTable("after recording")
        for row in range(table.rowCount):
            self.assertEqual(table.cellWidget(row, proxyColumn).property("SequencesSelfTestRowIndex"), row, "table rows must not be recreated")

        # Changes while another module is shown
        slicer.util.selectModule("Data")
        slicer.app.processEvents()
        sequenceNodes.append(createSequence("TableTestSequence3"))
        sequencesLogic.AddSynchronizedNode(sequenceNodes[2], None, browserNode)
        sequenceNodes[0].SetName("TableTestSequence1RenamedInOtherModule")
        browserNode.SetRecording(sequenceNodes[1], not browserNode.GetRecording(sequenceNodes[1]))
        # Deleting a proxy node must not add or change any sequence node
        numberOfSequenceNodes = slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLSequenceNode")
        slicer.mrmlScene.RemoveNode(replacementProxyNode)
        slicer.app.processEvents()
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLSequenceNode"), numberOfSequenceNodes)
        slicer.util.selectModule("Sequences")
        checkTable("after changes were made while another module was shown")
        self.assertEqual(table.rowCount, 3)

        # Remove sequence nodes
        browserNode.RemoveSynchronizedSequenceNode(sequenceNodes[2].GetID())
        checkTable("after sequence node is removed from the browser node")
        self.assertEqual(table.rowCount, 2)
        slicer.mrmlScene.RemoveNode(sequenceNodes[1])
        checkTable("after sequence node is removed from the scene")
        self.assertEqual(table.rowCount, 1)

        # Recording must not log an error if a sequence node has no proxy node.
        # The proxy node is not created again automatically if playback is disabled for the sequence node.
        sequenceNodeWithoutProxy = createSequence("TableTestSequenceWithoutProxy")
        sequencesLogic.AddSynchronizedNode(sequenceNodeWithoutProxy, None, browserNode)
        errorEvents = []
        errorObserverTag = sequenceNodeWithoutProxy.AddObserver(vtk.vtkCommand.ErrorEvent, lambda caller, event: errorEvents.append(caller))
        browserNode.SetRecording(sequenceNodeWithoutProxy, True)
        browserNode.SetPlayback(sequenceNodeWithoutProxy, False)
        checkTable("after sequence node is added")
        # Delete the proxy node while another module is shown (if the node is deleted while it is selected
        # in the table then a new proxy node is created)
        slicer.util.selectModule("Data")
        slicer.mrmlScene.RemoveNode(browserNode.GetProxyNode(sequenceNodeWithoutProxy))
        slicer.app.processEvents()
        self.assertIsNone(browserNode.GetProxyNode(sequenceNodeWithoutProxy))
        numberOfItemsBeforeRecording = sequenceNodeWithoutProxy.GetNumberOfDataNodes()
        browserNode.SaveProxyNodesState()
        sequenceNodeWithoutProxy.RemoveObserver(errorObserverTag)
        self.assertEqual(sequenceNodeWithoutProxy.GetNumberOfDataNodes(), numberOfItemsBeforeRecording)
        self.assertEqual(len(errorEvents), 0)
        slicer.util.selectModule("Sequences")
        checkTable("after proxy node is deleted")

        slicer.util.selectModule(originalModuleName)
        self.delayDisplay("Test passed for synchronized nodes table")
