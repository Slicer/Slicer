/*=auto=========================================================================

 Portions (c) Copyright 2005 Brigham and Women's Hospital (BWH)
 All Rights Reserved.

 See COPYRIGHT.txt
 or http://www.slicer.org/copyright/copyright.txt for details.

 Program:   3D Slicer

=========================================================================auto=*/

#ifndef __vtkSlicerCLIExecution_h
#define __vtkSlicerCLIExecution_h

// Slicer includes
#include "vtkSlicerCLIModuleLogic.h"

// SlicerExecutionModel includes
#include <ModuleProcessInformation.h>

// MRML includes
#include <vtkMRMLAbstractLogic.h>
#include <vtkMRMLCommandLineModuleNode.h>
#include <vtkMRMLScene.h>

// VTK includes
#include <vtkNew.h>
#include <vtkSmartPointer.h>

// STL includes
#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

class vtkSlicerApplicationLogic;

/// \brief Runs a prepared CLI module once and reports its status and output.
///
/// This class is for internal use of vtkSlicerCLIModuleLogic (it is not exported and not Python-wrapped).
///
/// It is created by vtkSlicerCLIModuleLogic::PrepareExecution() in the main thread, then it executes the module
/// (in the processing thread or in the calling thread), and finally the results are loaded in the main thread
/// (vtkSlicerCLIModuleLogic::FinishExecution()).
///
/// The thread that runs the execution must not modify the node (including its process information), therefore
/// status, output, and progress are stored in this object and they are copied to the node in the main thread.
///
/// The execution is scheduled on this object and not on the logic, because a scheduled task keeps a reference
/// to the object that runs it (which must be a vtkMRMLAbstractLogic). This way the logic can be deleted while
/// it still has scheduled or running executions: the destructor of the logic cancels its executions and waits
/// for the running ones, so that no thread uses the logic after it is deleted.
class vtkSlicerCLIExecution : public vtkMRMLAbstractLogic
{
public:
  static vtkSlicerCLIExecution* New();
  vtkTypeMacro(vtkSlicerCLIExecution, vtkMRMLAbstractLogic);

  //
  // Scheduling
  //

  /// Schedule the execution in the processing thread. Returns false on failure.
  /// It can be called from any thread.
  bool Schedule(vtkSlicerApplicationLogic* appLogic);

  /// Run the execution in the current thread, unless it has been cancelled or started already.
  /// It can be called from any thread; from the main thread if the module is executed in the calling thread.
  void Run();

  /// Cancel the execution. Returns true if it was not started yet (then it will not be run).
  /// If \a wait is true then the method only returns when a running execution is stopped.
  /// It can be called from any thread; with \a wait enabled not from the thread that runs the execution.
  bool Cancel(bool wait);

  /// Returns true if the execution is running. It can be called from any thread.
  bool IsRunning();

  typedef std::map<std::string, std::string> MRMLIDToFileNameMap;
  typedef std::map<std::string, std::string> MRMLIDMap;

  //
  // Description of the execution. Unless it is noted otherwise at the method:
  // - Set methods must be called from the main thread, before the execution is scheduled or run.
  // - Get methods can be called from the main thread while the execution is not running,
  //   and from the thread that runs the execution while it is running.
  // - The returned containers must be only modified from the main thread, while the execution is not running.
  //

  /// Node that is executed. The thread that runs the execution must not modify it.
  void SetNode(vtkMRMLCommandLineModuleNode* node) { this->Node = node; }
  vtkMRMLCommandLineModuleNode* GetNode() { return this->Node; }

  /// Title of the module (for log messages).
  void SetModuleTitle(const std::string& title) { this->ModuleTitle = title; }

  /// Logic that runs the execution. It is set to nullptr when the logic is deleted.
  /// It must be set from the main thread, while the execution is not running.
  void SetLogic(vtkSlicerCLIModuleLogic* logic) { this->Logic = logic; }
  vtkSlicerCLIModuleLogic* GetLogic() { return this->Logic; }

  /// True if the module is executed in the thread that requested the execution (the main thread).
  /// It must be called from the main thread, before the execution is run.
  void SetExecuteInCallingThread(bool inCallingThread) { this->ExecuteInCallingThread = inCallingThread; }

  /// True if execution of the node has been requested again: this execution must not update the node anymore.
  /// It must be only set from the main thread (at any time); it can be read from any thread.
  void SetSuperseded(bool superseded) { this->Superseded = superseded; }
  bool IsSuperseded() { return this->Superseded; }

  /// Settings of the logic and the node that the thread that runs the execution needs.
  void SetHideWindow(bool hide) { this->HideWindow = hide; }
  void SetRedirectModuleStreams(bool redirect) { this->RedirectModuleStreams = redirect; }
  /// It can be called from any thread, at any time.
  void SetContinuousOutputUpdate(bool update) { this->ContinuousOutputUpdate = update; }

  /// Type of the module: command line or shared object (then the entry point is the function to call).
  typedef int (*EntryPointType)(int argc, char* argv[]);
  void SetEntryPoint(EntryPointType entryPoint) { this->EntryPoint = entryPoint; }
  void SetCommandType(vtkSlicerCLIModuleLogic::CommandLineModuleType commandType) { this->CommandType = commandType; }
  vtkSlicerCLIModuleLogic::CommandLineModuleType GetCommandType() { return this->CommandType; }
  std::vector<std::string>& GetCommandLineAsString() { return this->CommandLineAsString; }

  /// Files that the module reads and writes, by MRML node ID.
  MRMLIDToFileNameMap& GetNodesToReload() { return this->NodesToReload; }
  MRMLIDToFileNameMap& GetNodesToWrite() { return this->NodesToWrite; }

  /// Mini-scene (subset of the main scene that is passed to the module),
  /// and the map from MRML node IDs of the main scene to MRML node IDs of the mini-scene.
  vtkMRMLScene* GetMiniScene() { return this->MiniScene; }
  void SetMiniSceneFilename(const std::string& filename) { this->MiniSceneFilename = filename; }
  std::string GetMiniSceneFilename() { return this->MiniSceneFilename; }
  MRMLIDMap& GetSceneToMiniSceneMap() { return this->SceneToMiniSceneMap; }

  /// Temporary files. They are deleted when this object is deleted (if deleting of temporary files is enabled).
  std::set<std::string>& GetFilesToDelete() { return this->FilesToDelete; }
  void SetDeleteTemporaryFiles(bool deleteFiles) { this->DeleteTemporaryFiles = deleteFiles; }

  /// Process information of the execution. Its address is passed to in-process modules.
  /// Its content must be only accessed from the thread that runs the execution, except the Abort field,
  /// which is set by RequestAbort() from any thread (without synchronization, because modules read it directly).
  ModuleProcessInformation* GetProcessInformation() { return &this->ProcessInformation; }

  //
  // Communication between threads
  //

  /// Call the callback in the main thread, with this object as client data.
  /// It can be called from any thread; from the main thread if the module is executed in the calling thread.
  void ExecuteInMainThread(void (*callback)(vtkObject*, unsigned long, void*, void*));

  /// Request the execution to stop. It can be called from any thread.
  void RequestAbort();
  /// Returns true if the execution has been requested to stop. It can be called from any thread.
  bool IsAbortRequested() const { return this->AbortRequested; }

protected:
  vtkSlicerCLIExecution();
  /// Deletes the temporary files of the execution. It can be called in any thread.
  ~vtkSlicerCLIExecution() override;

  /// Copy the reported status, output, and progress to the node, without invoking Modified event of the node.
  /// It must be only called from the main thread.
  static void CopyToNodeCallback(vtkObject* caller, unsigned long eid, void* clientData, void* callData);

  /// Task function of the scheduled execution. It is called by the application logic, in the processing thread.
  void RunScheduled(void* clientData);

  //
  // Executing the module
  //

  /// Execute the module and wait until it is completed or cancelled. It does not modify the node or the scene.
  /// It must be only called from the thread that runs the execution.
  void Execute();

  /// Set the status, output text, and error text that are copied to the node by RequestNodeModified().
  /// They must be only called from the thread that runs the execution.
  void SetNodeStatus(int status);
  void SetOutputText(const std::string& text);
  void SetErrorText(const std::string& text);

  /// Request copying the status, output, and progress to the node and invoking its Modified event in the main thread.
  /// It does nothing if the execution is superseded.
  /// It must be only called from the thread that runs the execution.
  void RequestNodeModified();

  /// Check if cancel has been requested by another thread.
  /// It must be only called from the thread that runs the execution.
  void UpdateCancelRequest();

  /// Called by in-process modules to report that the progress is changed. Client data is this object.
  /// It must be only called from the thread that runs the execution.
  static void ProgressCallback(void*);

  /// Remove progress reporting information from process output
  /// (XML data elements, such as filter-progress, filter-stage-progress, filter-name, filter-comment).
  /// It can be called from any thread.
  static void RemoveProgressInfoFromProcessOutput(std::string& text);

private:
  vtkSlicerCLIExecution(const vtkSlicerCLIExecution&) = delete;
  void operator=(const vtkSlicerCLIExecution&) = delete;

  vtkSmartPointer<vtkMRMLCommandLineModuleNode> Node;
  std::string ModuleTitle;
  vtkSlicerCLIModuleLogic* Logic{ nullptr };
  bool ExecuteInCallingThread{ false };
  std::atomic<bool> Superseded{ false };
  bool HideWindow{ true };
  bool RedirectModuleStreams{ true };
  std::atomic<bool> ContinuousOutputUpdate{ false };
  EntryPointType EntryPoint{ nullptr };
  vtkSlicerCLIModuleLogic::CommandLineModuleType CommandType{ vtkSlicerCLIModuleLogic::CommandLineModule };
  std::vector<std::string> CommandLineAsString;
  MRMLIDToFileNameMap NodesToReload;
  MRMLIDToFileNameMap NodesToWrite;
  vtkNew<vtkMRMLScene> MiniScene;
  std::string MiniSceneFilename;
  MRMLIDMap SceneToMiniSceneMap;
  std::set<std::string> FilesToDelete;
  bool DeleteTemporaryFiles{ true };
  ModuleProcessInformation ProcessInformation;
  /// Status that the node will have when the reported values are copied to it. See SetNodeStatus().
  int NodeStatus{ vtkMRMLCommandLineModuleNode::Running };

  std::atomic<bool> AbortRequested{ false };

  enum RunStateType
  {
    NotStarted,
    Running,
    Finished,
    Cancelled ///< cancelled before it was started
  };
  /// Protects RunState.
  std::mutex RunStateLock;
  /// Notified when RunState is changed.
  std::condition_variable RunStateChanged;
  /// It must be only used by GetRunState(), ChangeRunState(), and WaitForRunStateChangeFrom().
  RunStateType RunState{ NotStarted };
  /// Get the run state. It can be called from any thread.
  RunStateType GetRunState();
  /// Change the run state from \a from to \a to. Returns false (and changes nothing) if the run state is not \a from.
  /// It can be called from any thread.
  bool ChangeRunState(RunStateType from, RunStateType to);
  /// Wait until the run state is not \a from.
  /// It can be called from any thread; for change from Running not from the thread that runs the execution.
  void WaitForRunStateChangeFrom(RunStateType from);

  /// Protects the member variables below: what the executing thread reported and is not copied to the node yet.
  std::mutex ReportedLock;
  bool CopyToNodeRequested{ false };
  bool NodeStatusReported{ false };
  bool OutputTextReported{ false };
  bool ErrorTextReported{ false };
  int ReportedNodeStatus{ vtkMRMLCommandLineModuleNode::Running };
  std::string ReportedOutputText;
  std::string ReportedErrorText;
  std::string ReportedProgressMessage;
  float ReportedProgress{ 0.f };
  float ReportedStageProgress{ 0.f };
  double ReportedElapsedTime{ 0. };
};

#endif
