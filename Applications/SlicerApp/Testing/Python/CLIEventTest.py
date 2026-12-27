import re

import qt
import vtk

import slicer
from slicer.util import VTKObservationMixin
from slicer.ScriptedLoadableModule import *


#
# CLIEventTest
#


class CLIEventTest(ScriptedLoadableModule):
    def __init__(self, parent):
        parent.title = "CLIEventTest"  # TODO make this more human readable by adding spaces
        parent.categories = ["Testing.TestCases"]
        parent.dependencies = ["CLI4Test"]
        parent.contributors = ["Johan Andruejol (Kitware)"]
        parent.helpText = """
    This is a self test that tests that CLI send all the event properly.
    """
        parent.acknowledgementText = """"""  # replace with organization, grant and thanks.
        self.parent = parent

        # Add this test to the SelfTest module's list for discovery when the module
        # is created.  Since this module may be discovered before SelfTests itself,
        # create the list if it doesn't already exist.
        try:
            slicer.selfTests
        except AttributeError:
            slicer.selfTests = {}
        slicer.selfTests["CLIEventTest"] = self.runTest

    def runTest(self):
        tester = CLIEventTestTest()
        tester.runTest()


#
# CLIEventTestWidget
#


class CLIEventTestWidget(ScriptedLoadableModuleWidget):
    def setup(self):
        ScriptedLoadableModuleWidget.setup(self)


#
# CLIEventTestLogic
#


class CLIEventTestLogic(VTKObservationMixin):
    def __init__(self):
        VTKObservationMixin.__init__(self)

        cli = slicer.vtkMRMLCommandLineModuleNode()
        self.StatusModifiedEvent = cli.StatusModifiedEvent
        self.StatusEvents = []

        self.ExecutionFinished = False
        self.StatusEventCallback = None

    def runCLI(self, cliModule, cliNode, parameters, wait_for_completion):
        self.addObserver(cliNode, self.StatusModifiedEvent, self.onCLIModified)
        cliNode = slicer.cli.run(cliModule, cliNode, parameters, wait_for_completion)

    def onCLIModified(self, cliNode, event):
        print("-- " + cliNode.GetStatusString() + ":" + cliNode.GetName())
        self.StatusEvents.append(cliNode.GetStatus())

        if not cliNode.IsBusy():
            self.removeObserver(cliNode, self.StatusModifiedEvent, self.onCLIModified)
            self.ExecutionFinished = True

        if self.StatusEventCallback:
            self.StatusEventCallback(cliNode)


#
# CLIEventTestLogic
#


class CLIEventTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        """Reset the state for testing."""

    def _stopWhenTestIsFinished(self, cliNode, observerTag=None):
        """Cancel the module and remove the observer when the test is finished, even if the test fails.
        A long-running module or an observer that is left behind would disturb the tests that follow.
        """

        def cleanup():
            if observerTag is not None:
                cliNode.RemoveObserver(observerTag)
            cliNode.Cancel()

        self.addCleanup(cleanup)

    def runTest(self):
        """Run as few or as many tests as needed here."""
        self.setUp()
        self.test_CLIStatusEventTestSynchronous()
        self.test_CLIStatusEventTestAsynchronous()
        self.test_CLIStatusEventTestCancel()
        self.test_CLIStatusEventOnErrorTestSynchronous()
        self.test_CLIStatusEventOnErrorTestAsynchronous()
        self.test_SubjectHierarchyReference()
        self.test_CLIProgressBarDetails()
        self.test_CLIProgressBarProgress()
        self.test_CLIReapplyWhileRunningAsynchronous()
        self.test_CLIReapplyWhileRunningSynchronous()
        self.test_CLICancelNodeNotInSceneWhileRunning()
        self.test_CLICancelNodeNotInSceneBeforeStart()
        self.test_CLIExecutionsWithSameInput()
        self.test_CLIReapplyResults()

    # Testing a the status event on a normal execution
    def test_CLIStatusEventTestSynchronous(self):
        self._testCLIStatusEventTest(True)

    def test_CLIStatusEventTestAsynchronous(self):
        self._testCLIStatusEventTest(False)

    def _testCLIStatusEventTest(self, wait_for_completion):
        self.delayDisplay("Testing status events for a normal execution of a CLI")

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        logic = CLIEventTestLogic()
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Addition"
        parameters["OutputFile"] = tempFile.fileName()

        cliModule = slicer.modules.cli4test
        cli = slicer.cli.createNode(cliModule)
        self.assertEqual(cli.GetStatus(), cli.Idle)

        logic.runCLI(cliModule, cli, parameters, wait_for_completion)

        while not logic.ExecutionFinished:
            self.delayDisplay("Waiting for module to complete...")

        cli = slicer.vtkMRMLCommandLineModuleNode()
        expectedEvents = []
        if not wait_for_completion:
            expectedEvents.append(cli.Scheduled)
        expectedEvents.append(cli.Completed)

        # Ignore cli.Running event (it may or may not be fired)
        if cli.Running in logic.StatusEvents:
            logic.StatusEvents.remove(cli.Running)

        self.assertEqual(logic.StatusEvents, expectedEvents)
        self.delayDisplay("Testing normal execution Passed")

    # Testing the status event on a bad execution
    def test_CLIStatusEventOnErrorTestSynchronous(self):
        self._testCLIStatusEventOnErrorTest(True)

    def test_CLIStatusEventOnErrorTestAsynchronous(self):
        self._testCLIStatusEventOnErrorTest(False)

    def _testCLIStatusEventOnErrorTest(self, wait_for_completion):
        self.delayDisplay("Testing status events for a bad execution of a CLI")

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        logic = CLIEventTestLogic()
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Fail"
        parameters["OutputFile"] = tempFile.fileName()

        cliModule = slicer.modules.cli4test
        cli = slicer.cli.createNode(cliModule)
        self.assertEqual(cli.GetStatus(), cli.Idle)

        logic.runCLI(cliModule, cli, parameters, wait_for_completion)

        while not logic.ExecutionFinished:
            self.delayDisplay("Waiting for module to complete...")

        cli = slicer.vtkMRMLCommandLineModuleNode()
        expectedEvents = []
        if not wait_for_completion:
            expectedEvents.append(cli.Scheduled)
        expectedEvents.append(cli.CompletedWithErrors)

        # Ignore cli.Running event (it may or may not be fired)
        if cli.Running in logic.StatusEvents:
            logic.StatusEvents.remove(cli.Running)

        self.assertEqual(logic.StatusEvents, expectedEvents)
        self.delayDisplay("Testing bad execution Passed")

    # Testing a the status event when canceling
    def test_CLIStatusEventTestCancel(self):
        self.delayDisplay("Testing status events when cancelling the execution of a CLI")

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        logic = CLIEventTestLogic()
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Addition"
        parameters["OutputFile"] = tempFile.fileName()

        cliModule = slicer.modules.cli4test
        cli = slicer.cli.createNode(cliModule)
        self.assertEqual(cli.GetStatus(), cli.Idle)

        logic.runCLI(cliModule, cli, parameters, False)
        cli.Cancel()

        while not logic.ExecutionFinished:
            self.delayDisplay("Waiting for module to complete...")

        expectedEvents = [
            cli.Scheduled,
            cli.Cancelling,
            cli.Cancelled,
        ]

        # Ignore cli.Running event (it may or may not be fired)
        if cli.Running in logic.StatusEvents:
            logic.StatusEvents.remove(cli.Running)

        self.assertEqual(logic.StatusEvents, expectedEvents)
        self.delayDisplay("Testing cancelled execution Passed")

    def test_SubjectHierarchyReference(self):
        self.delayDisplay("Test that output node moved to referenced node location in subject hierarchy")

        self.delayDisplay("Load input volume")
        import SampleData

        inputVolume = SampleData.downloadSample("MRHead")

        self.delayDisplay("Create subject hierarchy of input volume")
        shNode = slicer.vtkMRMLSubjectHierarchyNode.GetSubjectHierarchyNode(slicer.mrmlScene)
        self.patientItemID = shNode.CreateSubjectItem(shNode.GetSceneItemID(), "John Doe")
        self.studyItemID = shNode.CreateStudyItem(self.patientItemID, "Some study")
        self.folderItemID = shNode.CreateFolderItem(self.studyItemID, "Some group")
        shNode.SetItemParent(shNode.GetItemByDataNode(inputVolume), self.folderItemID)

        outputVolume = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeNode")
        # New node is expected to be created in the subject hierarchy root
        self.assertEqual(shNode.GetItemParent(shNode.GetItemByDataNode(outputVolume)), shNode.GetSceneItemID())

        self.delayDisplay("Run CLI module")
        cliParams = {"InputVolume": inputVolume.GetID(), "OutputVolume": outputVolume.GetID(), "ThresholdValue": 100, "ThresholdType": "Above"}
        cliNode = slicer.cli.run(slicer.modules.thresholdscalarvolume, None, cliParams, wait_for_completion=True)

        # After CLI execution is completed, output volume must be in the same folder as the referenced node
        self.assertEqual(shNode.GetItemParent(shNode.GetItemByDataNode(outputVolume)), shNode.GetItemParent(shNode.GetItemByDataNode(inputVolume)))

        # After pending events are processed, the output volume must be in the same subject hierarchy folder
        slicer.app.processEvents()
        self.assertEqual(shNode.GetItemParent(shNode.GetItemByDataNode(outputVolume)), shNode.GetItemParent(shNode.GetItemByDataNode(inputVolume)))

    # Testing that error text of a completed CLI is displayed automatically in the progress bar
    def test_CLIProgressBarDetails(self):
        cliNode = slicer.cli.createNode(slicer.modules.cli4test)
        progressBar = slicer.qSlicerCLIProgressBar()
        progressBar.setCommandLineModuleNode(cliNode)
        detailsTextBrowser = progressBar.findChild("QTextBrowser", "DetailsTextBrowser")

        for status, errorText, expectedVisible in [
            (cliNode.Completed, "", False),
            (cliNode.Running, "error", False),
            (cliNode.Completed, "error", True),
            (cliNode.Scheduled, "", False),
            (cliNode.CompletedWithErrors, "error", True),
            (cliNode.CompletedWithErrors, "", False),
        ]:
            cliNode.SetErrorText(errorText, False)
            cliNode.SetStatus(status, False)
            cliNode.Modified()
            slicer.app.processEvents()
            self.assertEqual(not detailsTextBrowser.isHidden(), expectedVisible, f"status={status}, errorText={errorText}")

        progressBar.setCommandLineModuleNode(None)
        progressBar.deleteLater()
        slicer.mrmlScene.RemoveNode(cliNode)

    # Testing that progress, stage progress, progress message, and elapsed time of a running CLI
    # are displayed in the progress bar
    def test_CLIProgressBarProgress(self):
        self.delayDisplay("Testing display of progress of a running CLI")

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        numberOfSteps = 10
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Addition"
        parameters["OutputFile"] = tempFile.fileName()
        parameters["ProgressSteps"] = numberOfSteps
        parameters["ProgressStepDelayMs"] = 300

        cliModule = slicer.modules.cli4test
        cliNode = slicer.cli.createNode(cliModule)

        progressBarWidget = slicer.qSlicerCLIProgressBar()
        progressBarWidget.setCommandLineModuleNode(cliNode)
        progressBar = progressBarWidget.findChild("QProgressBar", "ProgressBar")
        stageProgressBar = progressBarWidget.findChild("QProgressBar", "StageProgressBar")
        statusLabel = progressBarWidget.findChild("QLabel", "StatusLabel")

        # Record what is displayed while the module is running
        # (progress bar maximum is 0 while there is no progress information yet)
        progressValues = []
        stageProgressValues = []
        progressMessages = []
        elapsedTimes = []

        def recordDisplayedProgress():
            if cliNode.GetStatus() != cliNode.Running or progressBar.maximum == 0:
                return
            # Progress and stage progress are updated together
            self.assertLessEqual(abs(stageProgressBar.value - progressBar.value / 2), 1)
            if not progressValues or progressValues[-1] != progressBar.value:
                progressValues.append(progressBar.value)
                stageProgressValues.append(stageProgressBar.value)
            if not progressMessages or progressMessages[-1] != stageProgressBar.format:
                progressMessages.append(stageProgressBar.format)
            elapsedTime = re.search(r"\(([0-9.]+)s\)", statusLabel.text)
            if elapsedTime and (not elapsedTimes or elapsedTimes[-1] != float(elapsedTime.group(1))):
                elapsedTimes.append(float(elapsedTime.group(1)))

        slicer.cli.run(cliModule, cliNode, parameters, False)
        timer = qt.QElapsedTimer()
        timer.start()
        while cliNode.IsBusy():
            self.assertLess(timer.elapsed(), 60000, "CLI module has not completed")
            slicer.app.processEvents()
            recordDisplayedProgress()
        slicer.app.processEvents()

        print(f"Displayed progress values: {progressValues}")
        print(f"Displayed stage progress values: {stageProgressValues}")
        print(f"Displayed progress messages: {progressMessages}")
        print(f"Displayed elapsed times: {elapsedTimes}")

        self.assertEqual(cliNode.GetStatus(), cliNode.Completed)

        # Progress: the module reports 10%, 20%, ... 100%. Not all values may be displayed (updates
        # may be merged), but several of them must be, in increasing order.
        # Displayed value may differ by 1 from the reported value due to rounding.
        self.assertGreaterEqual(len(progressValues), 3)
        self.assertEqual(progressValues, sorted(progressValues))
        for progressValue in progressValues:
            self.assertLessEqual(min(progressValue % 10, 10 - progressValue % 10), 1)

        # Stage progress
        self.assertGreaterEqual(len(stageProgressValues), 3)
        self.assertEqual(stageProgressValues, sorted(stageProgressValues))

        # Progress message
        expectedProgressMessages = [f"Step {step} of {numberOfSteps}" for step in range(1, numberOfSteps + 1)]
        self.assertGreaterEqual(len(progressMessages), 3)
        for progressMessage in progressMessages:
            self.assertIn(progressMessage, expectedProgressMessages)
        self.assertEqual(progressMessages, sorted(progressMessages, key=expectedProgressMessages.index))

        # Elapsed time is only measured if the module is executed in a separate process
        if cliNode.GetModuleType() == "CommandLineModule":
            self.assertGreaterEqual(len(elapsedTimes), 3)
            self.assertEqual(elapsedTimes, sorted(elapsedTimes))
            self.assertGreater(elapsedTimes[-1], 1.0)
            # Elapsed time is still displayed after completion
            self.assertIsNotNone(re.search(r"\(([0-9.]+)s\)", statusLabel.text))

        # After completion, progress is complete and the status is displayed
        self.assertEqual(progressBar.maximum, 100)
        self.assertEqual(progressBar.value, 100)
        self.assertIn(cliNode.GetStatusString(), statusLabel.text)

        progressBarWidget.setCommandLineModuleNode(None)
        progressBarWidget.deleteLater()
        slicer.mrmlScene.RemoveNode(cliNode)

    def test_CLIReapplyWhileRunningAsynchronous(self):
        self._testCLIReapplyWhileRunning(wait_for_completion=False)

    def test_CLIReapplyWhileRunningSynchronous(self):
        self._testCLIReapplyWhileRunning(wait_for_completion=True)

    def _testCLIReapplyWhileRunning(self, wait_for_completion):
        self.delayDisplay("Testing running a CLI again while it is still running, wait_for_completion=%s" % wait_for_completion)

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        # The first execution would take 10 minutes
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Addition"
        parameters["OutputFile"] = tempFile.fileName()
        parameters["ProgressSteps"] = 1200
        parameters["ProgressStepDelayMs"] = 500

        cliModule = slicer.modules.cli4test
        cliNode = slicer.cli.createNode(cliModule)

        statusEvents = []
        observerTag = cliNode.AddObserver(cliNode.StatusModifiedEvent, lambda caller, event: statusEvents.append(caller.GetStatus()))
        self._stopWhenTestIsFinished(cliNode, observerTag)

        slicer.cli.run(cliModule, cliNode, parameters, False)
        timer = qt.QElapsedTimer()
        timer.start()
        while cliNode.GetStatus() != cliNode.Running or cliNode.GetProgress() == 0:
            self.assertLess(timer.elapsed(), 30000, "CLI module has not started")
            slicer.app.processEvents()

        # Run it again with different parameters: the first execution must be cancelled
        slicer.cli.run(cliModule, cliNode, {"InputValue1": 5, "ProgressSteps": 2, "ProgressStepDelayMs": 100}, wait_for_completion)
        timer.start()
        while cliNode.IsBusy():
            self.assertLess(timer.elapsed(), 30000, "CLI module has not completed")
            slicer.app.processEvents()
        # Give the cancelled execution a chance to update the node (it must not)
        timer.start()
        while timer.elapsed() < 1000:
            slicer.app.processEvents()
        cliNode.RemoveObserver(observerTag)

        print(f"Status events: {statusEvents}")
        self.assertEqual(cliNode.GetStatus(), cliNode.Completed)
        # Running and Completing events are ignored (they may or may not be fired)
        statusEvents = [status for status in statusEvents if status not in [cliNode.Running, cliNode.Completing]]
        expectedEvents = [cliNode.Scheduled, cliNode.Cancelled]
        if not wait_for_completion:
            expectedEvents.append(cliNode.Scheduled)
        expectedEvents.append(cliNode.Completed)
        self.assertEqual(statusEvents, expectedEvents)
        # Result of the second execution
        with open(tempFile.fileName()) as outputFile:
            self.assertEqual(float(outputFile.read().strip()), 7.0)

    def test_CLICancelNodeNotInSceneWhileRunning(self):
        self._testCLICancelNodeNotInScene(waitUntilRunning=True)

    def test_CLICancelNodeNotInSceneBeforeStart(self):
        self._testCLICancelNodeNotInScene(waitUntilRunning=False)

    def _testCLICancelNodeNotInScene(self, waitUntilRunning):
        self.delayDisplay("Testing cancelling the execution of a CLI node that is not in the scene, waitUntilRunning=%s" % waitUntilRunning)

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        # The execution would take 10 minutes
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Addition"
        parameters["OutputFile"] = tempFile.fileName()
        parameters["ProgressSteps"] = 1200
        parameters["ProgressStepDelayMs"] = 500

        cliModule = slicer.modules.cli4test
        cliNode = cliModule.logic().CreateNode()
        # CreateNode() returns a new object that the caller owns, but the Python wrapper is not aware of this
        # and it adds its own reference
        cliNode.UnRegister(None)
        self.assertIsNone(cliNode.GetScene())

        statusEvents = []
        observerTag = cliNode.AddObserver(cliNode.StatusModifiedEvent, lambda caller, event: statusEvents.append(caller.GetStatus()))
        self._stopWhenTestIsFinished(cliNode, observerTag)

        timer = qt.QElapsedTimer()
        blockingNode = None
        if not waitUntilRunning:
            # Executions are run one after the other, therefore the node is certainly not started
            # while another module is running.
            blockingNode = slicer.cli.run(cliModule, None, parameters, False)
            self._stopWhenTestIsFinished(blockingNode)
            timer.start()
            while blockingNode.GetStatus() != blockingNode.Running:
                self.assertLess(timer.elapsed(), 30000, "Blocking CLI module has not started")
                slicer.app.processEvents()

        slicer.cli.run(cliModule, cliNode, parameters, False)
        timer.start()
        while waitUntilRunning and (cliNode.GetStatus() != cliNode.Running or cliNode.GetProgress() == 0):
            self.assertLess(timer.elapsed(), 30000, "CLI module has not started")
            slicer.app.processEvents()

        # The logic observes the node (to notice the cancel request) only until the execution is finished
        eventBroker = slicer.vtkEventBroker.GetInstance()
        self.assertTrue(eventBroker.GetObservationExist(cliNode, vtk.vtkCommand.ModifiedEvent, cliModule.logic()))

        cliNode.Cancel()
        timer.start()
        while cliNode.IsBusy():
            self.assertLess(timer.elapsed(), 30000, "CLI module has not been cancelled")
            slicer.app.processEvents()
        # Status events are invoked with a delay
        timer.start()
        while timer.elapsed() < 500:
            slicer.app.processEvents()
        cliNode.RemoveObserver(observerTag)
        self.assertFalse(eventBroker.GetObservationExist(cliNode, vtk.vtkCommand.ModifiedEvent, cliModule.logic()))

        print(f"Status events: {statusEvents}")
        self.assertEqual(cliNode.GetStatus(), cliNode.Cancelled)
        if waitUntilRunning:
            self.assertEqual(statusEvents, [cliNode.Scheduled, cliNode.Running, cliNode.Cancelling, cliNode.Cancelled])
        else:
            # The execution was not started
            self.assertEqual(statusEvents, [cliNode.Scheduled, cliNode.Cancelling, cliNode.Cancelled])
            blockingNode.Cancel()
            timer.start()
            while blockingNode.IsBusy():
                self.assertLess(timer.elapsed(), 30000, "Blocking CLI module has not been cancelled")
                slicer.app.processEvents()
            slicer.mrmlScene.RemoveNode(blockingNode)

    def test_CLIExecutionsWithSameInput(self):
        self.delayDisplay("Testing executions that use the same input node")

        # The input node is passed to the module in a file. Input files of an execution are written when the execution
        # is requested (when previous executions may be still running), and each execution deletes its files when it is
        # finished, therefore each execution must use its own files.
        tableNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTableNode")
        column = tableNode.AddColumn()
        column.SetName("Values")
        tableNode.AddEmptyRow()
        tableNode.SetCellText(0, 0, "1")

        cliModule = slicer.modules.cli4test
        tempFiles = []
        cliNodes = []
        outputTableNodes = []
        for _ in range(3):
            tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
            self.assertTrue(tempFile.open())
            tempFiles.append(tempFile)
            parameters = {}
            parameters["InputValue1"] = 1
            parameters["InputValue2"] = 2
            parameters["OperationType"] = "Addition"
            parameters["OutputFile"] = tempFile.fileName()
            parameters["InputTable"] = tableNode
            # The module copies the input table to the output table
            outputTableNodes.append(slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTableNode"))
            parameters["OutputTable"] = outputTableNodes[-1]
            # The module reads the input after the progress steps
            parameters["ProgressSteps"] = 4
            parameters["ProgressStepDelayMs"] = 250
            cliNodes.append(slicer.cli.run(cliModule, None, parameters, False))
        # Apply the last node again: its previous execution is cancelled and it deletes its files
        slicer.cli.run(cliModule, cliNodes[-1], parameters, False)

        timer = qt.QElapsedTimer()
        timer.start()
        while any(cliNode.IsBusy() for cliNode in cliNodes):
            self.assertLess(timer.elapsed(), 60000, "CLI modules have not been completed")
            slicer.app.processEvents()

        # Results are loaded with a delay
        timer.start()
        while timer.elapsed() < 500:
            slicer.app.processEvents()

        for cliNode, outputTableNode in zip(cliNodes, outputTableNodes, strict=True):
            self.assertEqual(cliNode.GetStatus(), cliNode.Completed, cliNode.GetErrorText())
            self.assertEqual(outputTableNode.GetNumberOfRows(), 1)
            self.assertEqual(outputTableNode.GetCellText(0, 0), "1")
            slicer.mrmlScene.RemoveNode(cliNode)
            slicer.mrmlScene.RemoveNode(outputTableNode)
        slicer.mrmlScene.RemoveNode(tableNode)

    def test_CLIReapplyResults(self):
        self.delayDisplay("Testing that the output is the result of the last execution when a CLI is applied again")

        inputTableNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTableNode")
        column = inputTableNode.AddColumn()
        column.SetName("Values")
        inputTableNode.AddEmptyRow()
        outputTableNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTableNode")

        tempFile = qt.QTemporaryFile("CLIEventTest-outputFile-XXXXXX")
        self.assertTrue(tempFile.open())

        # The module copies the input table to the output table
        parameters = {}
        parameters["InputValue1"] = 1
        parameters["InputValue2"] = 2
        parameters["OperationType"] = "Addition"
        parameters["OutputFile"] = tempFile.fileName()
        parameters["InputTable"] = inputTableNode
        parameters["OutputTable"] = outputTableNode
        parameters["ProgressSteps"] = 4
        parameters["ProgressStepDelayMs"] = 250

        cliModule = slicer.modules.cli4test
        timer = qt.QElapsedTimer()

        def waitForCompletion(cliNode):
            timer.start()
            while cliNode.IsBusy():
                self.assertLess(timer.elapsed(), 30000, "CLI module has not been completed")
                slicer.app.processEvents()
            # Results are loaded with a delay
            timer.start()
            while timer.elapsed() < 500:
                slicer.app.processEvents()

        # Apply again while the module is running
        inputTableNode.SetCellText(0, 0, "first")
        cliNode = slicer.cli.run(cliModule, None, parameters, False)
        timer.start()
        while cliNode.GetStatus() != cliNode.Running:
            self.assertLess(timer.elapsed(), 30000, "CLI module has not started")
            slicer.app.processEvents()
        inputTableNode.SetCellText(0, 0, "second")
        slicer.cli.run(cliModule, cliNode, parameters, False)
        waitForCompletion(cliNode)
        self.assertEqual(cliNode.GetStatus(), cliNode.Completed, cliNode.GetErrorText())
        self.assertEqual(outputTableNode.GetCellText(0, 0), "second")

        # Apply again while results of the previous execution are being loaded
        inputTableNode.SetCellText(0, 0, "third")
        slicer.cli.run(cliModule, cliNode, parameters, False)
        timer.start()
        while cliNode.GetStatus() != cliNode.Completing and cliNode.IsBusy():
            self.assertLess(timer.elapsed(), 30000, "CLI module has not been completed")
            slicer.app.processEvents()
        # Loading of the results may be completed before it is noticed here
        print(f"Status when applied again: {cliNode.GetStatusString()}")
        inputTableNode.SetCellText(0, 0, "fourth")
        slicer.cli.run(cliModule, cliNode, parameters, False)
        waitForCompletion(cliNode)
        self.assertEqual(cliNode.GetStatus(), cliNode.Completed, cliNode.GetErrorText())
        self.assertEqual(outputTableNode.GetCellText(0, 0), "fourth")

        slicer.mrmlScene.RemoveNode(cliNode)
        slicer.mrmlScene.RemoveNode(inputTableNode)
        slicer.mrmlScene.RemoveNode(outputTableNode)
