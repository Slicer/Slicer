/*=auto=========================================================================

 Portions (c) Copyright 2005 Brigham and Women's Hospital (BWH)
 All Rights Reserved.

 See COPYRIGHT.txt
 or http://www.slicer.org/copyright/copyright.txt for details.

 Program:   3D Slicer

=========================================================================auto=*/

#include "vtkSlicerCLIExecution.h"

// Slicer includes
#include "vtkSlicerApplicationLogic.h"
#include "vtkSlicerTask.h"

// SlicerExecutionModel includes
#include <ModuleDescription.h>

// VTK includes
#include <vtkCallbackCommand.h>
#include <vtkObjectFactory.h>

// ITK includes
#include <itkMacro.h> // For itk::ExceptionObject

// ITKSYS includes
#include <itksys/Process.h>
#include <itksys/RegularExpression.hxx>
#include <itksys/SystemTools.hxx>

// STL includes
#include <cstring>
#include <iostream>
#include <sstream>

//----------------------------------------------------------------------------
vtkStandardNewMacro(vtkSlicerCLIExecution);

//----------------------------------------------------------------------------
vtkSlicerCLIExecution::vtkSlicerCLIExecution() = default;

//----------------------------------------------------------------------------
vtkSlicerCLIExecution::~vtkSlicerCLIExecution()
{
  // Delete the input files here, so that they are removed even if the execution is cancelled before it is started
  if (this->DeleteTemporaryFiles)
  {
    for (const std::string& fileToDelete : this->FilesToDelete)
    {
      if (itksys::SystemTools::FileExists(fileToDelete.c_str()) && !itksys::SystemTools::RemoveFile(fileToDelete.c_str()))
      {
        vtkGenericWarningMacro("Unable to delete temporary file " << fileToDelete);
      }
    }
  }
}

//----------------------------------------------------------------------------
bool vtkSlicerCLIExecution::Schedule(vtkSlicerApplicationLogic* appLogic)
{
  // The task keeps a reference to this object until the task is executed.
  vtkNew<vtkSlicerTask> task;
  task->SetTypeToProcessing();
  task->SetTaskFunction(this, (vtkSlicerTask::TaskFunctionPointer)&vtkSlicerCLIExecution::RunScheduled, nullptr);
  // The lock must not be held here, because the task may be executed immediately
  // (if the application logic has no processing thread).
  if (!appLogic->ScheduleTask(task))
  {
    this->Cancel(false);
    return false;
  }
  return true;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::RunScheduled(void* vtkNotUsed(clientData))
{
  this->Run();
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::Run()
{
  if (!this->ChangeRunState(NotStarted, Running))
  {
    // It has been started or cancelled already
    return;
  }
  this->Execute();
  // Load the results in the main thread
  this->ExecuteInMainThread(vtkSlicerCLIModuleLogic::FinishExecutionCallback);
  this->ChangeRunState(Running, Finished);
}

//----------------------------------------------------------------------------
bool vtkSlicerCLIExecution::ChangeRunState(RunStateType from, RunStateType to)
{
  std::lock_guard<std::mutex> lock(this->RunStateLock);
  if (this->RunState != from)
  {
    return false;
  }
  this->RunState = to;
  this->RunStateChanged.notify_all();
  return true;
}

//----------------------------------------------------------------------------
bool vtkSlicerCLIExecution::Cancel(bool wait)
{
  // If the execution is running then this requests it to stop.
  this->RequestAbort();
  if (this->ChangeRunState(NotStarted, Cancelled))
  {
    // The execution was not started yet. It will not be run (Run() only starts an execution that is not started),
    // therefore there is nothing to wait for.
    return true;
  }
  // The execution is running or it is finished already.
  if (wait)
  {
    this->WaitForRunStateChangeFrom(Running);
  }
  return false;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::WaitForRunStateChangeFrom(RunStateType from)
{
  // The lock is released while waiting. RunState is read directly, because the lock is held when it is checked.
  std::unique_lock<std::mutex> lock(this->RunStateLock);
  this->RunStateChanged.wait(lock, [this, from] { return this->RunState != from; });
}

//----------------------------------------------------------------------------
bool vtkSlicerCLIExecution::IsRunning()
{
  return this->GetRunState() == Running;
}

//----------------------------------------------------------------------------
vtkSlicerCLIExecution::RunStateType vtkSlicerCLIExecution::GetRunState()
{
  std::lock_guard<std::mutex> lock(this->RunStateLock);
  return this->RunState;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::SetNodeStatus(int status)
{
  std::lock_guard<std::mutex> lock(this->ReportedLock);
  this->NodeStatus = status;
  this->NodeStatusReported = true;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::SetOutputText(const std::string& text)
{
  std::lock_guard<std::mutex> lock(this->ReportedLock);
  this->ReportedOutputText = text;
  this->OutputTextReported = true;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::SetErrorText(const std::string& text)
{
  std::lock_guard<std::mutex> lock(this->ReportedLock);
  this->ReportedErrorText = text;
  this->ErrorTextReported = true;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::RequestNodeModified()
{
  if (this->Superseded)
  {
    // The node belongs to a newer execution
    return;
  }
  bool requestCopy = false;
  {
    std::lock_guard<std::mutex> lock(this->ReportedLock);
    this->ReportedNodeStatus = this->NodeStatus;
    this->ProcessInformation.ProgressMessage[sizeof(this->ProcessInformation.ProgressMessage) - 1] = '\0';
    this->ReportedProgressMessage = this->ProcessInformation.ProgressMessage;
    this->ReportedProgress = this->ProcessInformation.Progress;
    this->ReportedStageProgress = this->ProcessInformation.StageProgress;
    this->ReportedElapsedTime = this->ProcessInformation.ElapsedTime;
    // If a copy is already requested then that will copy the latest values
    requestCopy = !this->CopyToNodeRequested;
    this->CopyToNodeRequested = true;
  }
  if (requestCopy)
  {
    this->ExecuteInMainThread(vtkSlicerCLIExecution::CopyToNodeCallback);
  }
  this->Logic->GetApplicationLogic()->RequestModified(this->Node);
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::UpdateCancelRequest()
{
  if (this->IsAbortRequested() && this->NodeStatus == vtkMRMLCommandLineModuleNode::Running)
  {
    this->NodeStatus = vtkMRMLCommandLineModuleNode::Cancelling;
  }
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::ExecuteInMainThread(void (*callback)(vtkObject*, unsigned long, void*, void*))
{
  if (this->ExecuteInCallingThread)
  {
    callback(this, vtkCommand::NoEvent, this, nullptr);
    return;
  }
  vtkNew<vtkCallbackCommand> command;
  command->SetCallback(callback);
  this->Register(nullptr);
  command->SetClientData(this);
  command->SetClientDataDeleteCallback([](void* clientData) { static_cast<vtkSlicerCLIExecution*>(clientData)->UnRegister(nullptr); });
  // The application logic calls Modified() of the requested object in the main thread
  // (and it keeps a reference to the object until then).
  vtkNew<vtkObject> trigger;
  trigger->AddObserver(vtkCommand::ModifiedEvent, command);
  this->Logic->GetApplicationLogic()->RequestModified(trigger);
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::RequestAbort()
{
  this->AbortRequested = true;
  this->ProcessInformation.Abort = 1;
}

//----------------------------------------------------------------------------
void vtkSlicerCLIExecution::CopyToNodeCallback(vtkObject* vtkNotUsed(caller), unsigned long vtkNotUsed(eid), void* clientData, void* vtkNotUsed(callData))
{
  vtkSlicerCLIExecution* self = static_cast<vtkSlicerCLIExecution*>(clientData);
  vtkMRMLCommandLineModuleNode* node = self->Node;
  std::lock_guard<std::mutex> lock(self->ReportedLock);
  self->CopyToNodeRequested = false;
  if (self->Superseded)
  {
    // The node belongs to a newer execution
    return;
  }
  // If cancel has been requested since the execution was started then do not hide the request
  if (self->NodeStatusReported && !(node->GetStatus() == vtkMRMLCommandLineModuleNode::Cancelling && self->ReportedNodeStatus == vtkMRMLCommandLineModuleNode::Running))
  {
    node->SetStatus(self->ReportedNodeStatus, false);
  }
  if (self->OutputTextReported)
  {
    node->SetOutputText(self->ReportedOutputText, false);
  }
  if (self->ErrorTextReported)
  {
    node->SetErrorText(self->ReportedErrorText, false);
  }
  self->NodeStatusReported = false;
  self->OutputTextReported = false;
  self->ErrorTextReported = false;
  ModuleProcessInformation* processInformation = node->GetModuleDescription().GetProcessInformation();
  processInformation->Progress = self->ReportedProgress;
  processInformation->StageProgress = self->ReportedStageProgress;
  strncpy(processInformation->ProgressMessage, self->ReportedProgressMessage.c_str(), sizeof(processInformation->ProgressMessage) - 1);
  processInformation->ProgressMessage[sizeof(processInformation->ProgressMessage) - 1] = '\0';
  processInformation->ElapsedTime = self->ReportedElapsedTime;
}

//-----------------------------------------------------------------------------
// Execute a module that was prepared by vtkSlicerCLIModuleLogic::PrepareExecution().
//
// This may be called in a worker thread, therefore it must not modify any MRML node
// (the user interface is updated when a node is modified, which is only allowed in the main thread).
void vtkSlicerCLIExecution::Execute()
{
  const std::string& moduleTitle = this->ModuleTitle;
  EntryPointType entryPoint = this->EntryPoint;
  vtkSlicerCLIModuleLogic::CommandLineModuleType commandType = this->CommandType;
  std::vector<std::string>& commandLineAsString = this->CommandLineAsString;

  // This method may be executed in a thread other than the main thread, therefore it must not modify the node
  // (including its process information). Status, output, and progress are reported to the execution and they are
  // copied to the node in the main thread before each Modified event of the node.
  ModuleProcessInformation* processInformation = &this->ProcessInformation;

  // Check to see if this node/task has been cancelled
  if (this->IsAbortRequested())
  {
    this->SetOutputText("");
    this->SetErrorText("");
    this->SetNodeStatus(vtkMRMLCommandLineModuleNode::Cancelled);
    this->RequestNodeModified();
    return;
  }

  // Set the callback for progress.  This will only be used for the
  // scope of this function. It is called by in-process modules, in this thread.
  processInformation->SetProgressCallback(vtkSlicerCLIExecution::ProgressCallback, this);

  // Start rescheduling the output nodes events (events that are invoked in this thread).
  // The logic is valid while the execution is running, because its destructor waits until the execution is finished.
  if (commandType == vtkSlicerCLIModuleLogic::SharedObjectModule)
  {
    this->Logic->RescheduleEventsFromCurrentThread(true);
  }

  // copy the command line arguments into an array of pointers to
  // chars
  char** command = new char*[commandLineAsString.size() + 1];
  for (std::vector<std::string>::size_type i = 0; i < commandLineAsString.size(); ++i)
  {
    command[i] = const_cast<char*>(commandLineAsString[i].c_str());
  }
  command[commandLineAsString.size()] = nullptr;

  // print the command line
  //
  std::stringstream information0;
  information0 << moduleTitle << " command line: " << std::endl << std::endl;
  for (std::vector<std::string>::size_type i = 0; i < commandLineAsString.size(); ++i)
  {
    information0 << command[i] << " ";
  }
  vtkInfoMacro(<< information0.str());

  // run the filter
  //
  //
  // The process information, the output text, and the error text were reset in PrepareExecution()
  this->SetNodeStatus(vtkMRMLCommandLineModuleNode::Running);
  this->UpdateCancelRequest();

  this->RequestNodeModified();
  if (commandType == vtkSlicerCLIModuleLogic::CommandLineModule)
  {
    // Run as a command line module
    //
    //

    // Unset ITK_AUTOLOAD_PATH environment variable to prevent the CLI from
    // loading the itkMRMLIDIOPlugin plugin because executable CLIs read images
    // from file and not from shared memory. Worst the plugin in the CLI
    // could clash by loading libraries (ITK, VTK, MRML) other than the
    // statically linked to the executable.
    // Historically, there was an nvidia driver bug that causes the module
    // to fail on exit with undefined symbol.
    std::string saveITKAutoLoadPath;
    itksys::SystemTools::GetEnv("ITK_AUTOLOAD_PATH", saveITKAutoLoadPath);
    std::string emptyString("ITK_AUTOLOAD_PATH=");
    int putSuccess = itksys::SystemTools::PutEnv(const_cast<char*>(emptyString.c_str()));
    if (!putSuccess)
    {
      vtkErrorMacro("Unable to reset ITK_AUTOLOAD_PATH.");
    }
    //
    // now run the process
    //
    itksysProcess* process = itksysProcess_New();

    // The process object is not thread-safe: it is only used in this thread.
    // To stop the process, another thread must request the execution to abort.

    // setup the command
    itksysProcess_SetCommand(process, command);
    itksysProcess_SetOption(process, itksysProcess_Option_Detach, 0);
    // This only affects the itksys process behavior on Windows.
    itksysProcess_SetOption(process, itksysProcess_Option_HideWindow, this->HideWindow);
    // itksysProcess_SetTimeout(process, 5.0); // 5 seconds

    // execute the command
    itksysProcess_Execute(process);

    // restore the load path
    std::string putEnvString = ("ITK_AUTOLOAD_PATH=");
    putEnvString = putEnvString + saveITKAutoLoadPath;
    putSuccess = itksys::SystemTools::PutEnv(const_cast<char*>(putEnvString.c_str()));
    if (!putSuccess)
    {
      vtkErrorMacro("Unable to restore ITK_AUTOLOAD_PATH. ");
    }

    // Wait for the command to finish
    char* tbuffer;
    int length;
    int pipe;
    const double timeoutlimit = 0.1; // tenth of a second
    double timeout = timeoutlimit;
    std::string stdoutbuffer;
    std::string stdoutbufferWithoutProgressInfo; // stdout, with progress information removed
    std::string stderrbuffer;
    std::string::size_type tagend;
    std::string::size_type tagstart;
    while ((pipe = itksysProcess_WaitForData(process, &tbuffer, &length, &timeout)) != 0)
    {
      // increment the elapsed time
      bool enableUpdateOutputDuringExecution = this->ContinuousOutputUpdate;
      processInformation->ElapsedTime += (timeoutlimit - timeout);
      this->RequestNodeModified();

      // reset the timeout value
      timeout = timeoutlimit;

      // Check to see if the plugin was cancelled
      this->UpdateCancelRequest();
      if (this->IsAbortRequested())
      {
        itksysProcess_Kill(process);
        processInformation->Progress = 0;
        processInformation->StageProgress = 0;
        this->RequestNodeModified();
        break;
      }

      // Capture the output from the filter
      if (length != 0 && tbuffer != nullptr)
      {
        if (pipe == itksysProcess_Pipe_STDOUT)
        {
          // std::cout << "STDOUT: " << std::string(tbuffer, length) << std::endl;
          std::string stdoutNewContent(tbuffer, length);
          stdoutbuffer.append(stdoutNewContent);

          bool foundTag = false;
          // search for the last occurrence of </filter-progress>
          tagend = stdoutbuffer.rfind("</filter-progress>");
          if (tagend != std::string::npos)
          {
            tagstart = stdoutbuffer.rfind("<filter-progress>");
            if (tagstart != std::string::npos)
            {
              std::string progressString(stdoutbuffer, tagstart + 17, tagend - tagstart - 17);
              processInformation->Progress = atof(progressString.c_str());
              foundTag = true;
            }
          }
          // search for the last occurrence of </filter-stage-progress>
          tagend = stdoutbuffer.rfind("</filter-stage-progress>");
          if (tagend != std::string::npos)
          {
            tagstart = stdoutbuffer.rfind("<filter-stage-progress>");
            if (tagstart != std::string::npos)
            {
              std::string progressString(stdoutbuffer, tagstart + 23, tagend - tagstart - 23);
              processInformation->StageProgress = atof(progressString.c_str());
              foundTag = true;
            }
          }

          // search for the last occurrence of </filter-name>
          tagend = stdoutbuffer.rfind("</filter-name>");
          if (tagend != std::string::npos)
          {
            tagstart = stdoutbuffer.rfind("<filter-name>");
            if (tagstart != std::string::npos)
            {
              std::string filterString(stdoutbuffer, tagstart + 13, tagend - tagstart - 13);
              strncpy(processInformation->ProgressMessage, filterString.c_str(), 1023);
              foundTag = true;
            }
          }

          // search for the last occurrence of </filter-comment>
          tagend = stdoutbuffer.rfind("</filter-comment>");
          if (tagend != std::string::npos)
          {
            tagstart = stdoutbuffer.rfind("<filter-comment>");
            if (tagstart != std::string::npos)
            {
              std::string progressMessage(stdoutbuffer, tagstart + 16, tagend - tagstart - 16);
              strncpy(processInformation->ProgressMessage, progressMessage.c_str(), 1023);
              foundTag = true;
            }
          }
          if (enableUpdateOutputDuringExecution)
          {
            vtkSlicerCLIExecution::RemoveProgressInfoFromProcessOutput(stdoutNewContent);
            stdoutbufferWithoutProgressInfo.append(stdoutNewContent);
            this->SetOutputText(stdoutbufferWithoutProgressInfo);
          }
          if (foundTag || enableUpdateOutputDuringExecution)
          {
            this->RequestNodeModified();
          }
        }
        else if (pipe == itksysProcess_Pipe_STDERR)
        {
          stderrbuffer = stderrbuffer.append(tbuffer, length);
          if (enableUpdateOutputDuringExecution)
          {
            this->SetErrorText(stderrbuffer);
            this->RequestNodeModified();
          }
        }
      }
    }
    itksysProcess_WaitForExit(process, nullptr);

    vtkSlicerCLIExecution::RemoveProgressInfoFromProcessOutput(stdoutbuffer);
    if (stdoutbuffer.size() > 0)
    {
      vtkInfoMacro(<< moduleTitle << " standard output:\n\n" << stdoutbuffer);
    }
    this->SetOutputText(stdoutbuffer);

    if (stderrbuffer.size() > 0)
    {
      vtkErrorMacro(<< moduleTitle << " standard error:\n\n" << stderrbuffer);
    }
    this->SetErrorText(stderrbuffer);

    // check the exit state / error state of the process
    if (this->NodeStatus == vtkMRMLCommandLineModuleNode::Cancelling)
    {
      this->SetNodeStatus(vtkMRMLCommandLineModuleNode::Cancelled);
      this->RequestNodeModified();
    }
    else
    {
      int result = itksysProcess_GetState(process);
      if (result == itksysProcess_State_Exited)
      {
        // executable exited cleanly and must of done
        // "something"
        if (itksysProcess_GetExitValue(process) == 0)
        {
          // executable exited without errors,
          vtkInfoMacro(<< moduleTitle << " completed without errors");
        }
        else
        {
          vtkErrorMacro(<< moduleTitle << " completed with errors");
          this->SetNodeStatus(vtkMRMLCommandLineModuleNode::CompletedWithErrors);
          this->RequestNodeModified();
        }
      }
      else if (result == itksysProcess_State_Expired)
      {
        vtkErrorMacro(<< moduleTitle << " timed out");
        this->SetNodeStatus(vtkMRMLCommandLineModuleNode::CompletedWithErrors);
        this->RequestNodeModified();
      }
      else
      {
        std::string message;
        if (result == itksysProcess_State_Exception)
        {
          int excResult = itksysProcess_GetExitException(process);
          switch (excResult)
          {
            case itksysProcess_Exception_None: message = "terminated with no exceptions"; break;
            case itksysProcess_Exception_Fault: message = "terminated with a fault"; break;
            case itksysProcess_Exception_Illegal: message = "terminated with an illegal instruction"; break;
            case itksysProcess_Exception_Interrupt: message = "terminated with an interrupt"; break;
            case itksysProcess_Exception_Numerical: message = "terminated with a numerical fault"; break;
            case itksysProcess_Exception_Other: message = "terminated with an unknown exception"; break;
          }
        }
        else if (result == itksysProcess_State_Error)
        {
          message = "process was null when state was queried";
        }
        else
        {
          std::stringstream information;
          information << "unknown termination (result=" << result << ")";
          message = information.str();
        }
        vtkErrorMacro(<< moduleTitle << " " << message);
        this->SetNodeStatus(vtkMRMLCommandLineModuleNode::CompletedWithErrors);
        this->RequestNodeModified();
      }
    }

    // clean up
    itksysProcess_Delete(process);
  }
  else if (commandType == vtkSlicerCLIModuleLogic::SharedObjectModule)
  {
    // Run as a shared object module
    //
    //

    std::ostringstream coutstringstream;
    std::ostringstream cerrstringstream;
    std::streambuf* origcoutrdbuf = std::cout.rdbuf();
    std::streambuf* origcerrrdbuf = std::cerr.rdbuf();
    int returnValue = 0;
    try
    {
      if (this->RedirectModuleStreams)
      {
        // redirect the streams
        std::cout.rdbuf(coutstringstream.rdbuf());
        std::cerr.rdbuf(cerrstringstream.rdbuf());
      }

      // run the module
      if (entryPoint != nullptr)
      {
        returnValue = (*entryPoint)(commandLineAsString.size(), command);
      }

      // report the output
      if (coutstringstream.str().size() > 0)
      {
        vtkInfoMacro(<< moduleTitle + " standard output:\n\n" + coutstringstream.str());
      }
      this->SetOutputText(coutstringstream.str());
      if (cerrstringstream.str().size() > 0)
      {
        vtkErrorMacro(<< moduleTitle + " standard error:\n\n" + cerrstringstream.str());
      }
      this->SetErrorText(cerrstringstream.str());

      if (this->RedirectModuleStreams)
      {
        // reset the streams
        std::cout.rdbuf(origcoutrdbuf);
        std::cerr.rdbuf(origcerrrdbuf);
      }
    }
    catch (itk::ExceptionObject& exc)
    {
      // An in-process module that is requested to stop may throw an exception
      this->UpdateCancelRequest();
      if (this->NodeStatus == vtkMRMLCommandLineModuleNode::Cancelling)
      {
        vtkInfoMacro(<< moduleTitle << " cancelled.");
      }
      else
      {
        vtkErrorMacro(<< moduleTitle << " terminated with an exception: " << exc);
        this->SetNodeStatus(vtkMRMLCommandLineModuleNode::CompletedWithErrors);
        this->RequestNodeModified();
      }

      std::cout.rdbuf(origcoutrdbuf);
      std::cerr.rdbuf(origcerrrdbuf);
    }
    catch (...)
    {
      this->UpdateCancelRequest();
      if (this->NodeStatus == vtkMRMLCommandLineModuleNode::Cancelling)
      {
        vtkInfoMacro(<< moduleTitle << " cancelled.");
      }
      else
      {
        vtkErrorMacro(<< moduleTitle << " terminated with an unknown exception.");
        this->SetNodeStatus(vtkMRMLCommandLineModuleNode::CompletedWithErrors);
        this->RequestNodeModified();
      }

      std::cout.rdbuf(origcoutrdbuf);
      std::cerr.rdbuf(origcerrrdbuf);
    }
    this->UpdateCancelRequest();
    if (this->NodeStatus == vtkMRMLCommandLineModuleNode::Cancelling)
    {
      // A module that is requested to stop may return with an error code
      this->SetNodeStatus(vtkMRMLCommandLineModuleNode::Cancelled);
      this->RequestNodeModified();
    }
    // Check the return status of the module
    else if (returnValue)
    {
      vtkErrorMacro(<< moduleTitle << " returned " << returnValue << " which probably indicates an error.");
      this->SetNodeStatus(vtkMRMLCommandLineModuleNode::CompletedWithErrors);
      this->RequestNodeModified();
      std::cout.rdbuf(origcoutrdbuf);
      std::cerr.rdbuf(origcerrrdbuf);
    }
  }

  // Do not load the results if cancel was requested
  this->UpdateCancelRequest();

  if (this->NodeStatus == vtkMRMLCommandLineModuleNode::Cancelling)
  {
    this->SetNodeStatus(vtkMRMLCommandLineModuleNode::Cancelled);
    this->RequestNodeModified();
  }
  // If the module was executed successfully then the status remains Running until FinishExecution() is called.

  // reset the progress to zero
  processInformation->Progress = 0;
  processInformation->StageProgress = 0;
  this->RequestNodeModified();
  processInformation->SetProgressCallback(nullptr, nullptr);

  // Stop rescheduling the output nodes events.
  if (commandType == vtkSlicerCLIModuleLogic::SharedObjectModule)
  {
    this->Logic->RescheduleEventsFromCurrentThread(false);
  }

  // clean up
  //
  //
  delete[] command;

  // Results are loaded by vtkSlicerCLIModuleLogic::FinishExecution(), in the main thread.
}

//-----------------------------------------------------------------------------
void vtkSlicerCLIExecution::ProgressCallback(void* who)
{
  // The shared object plugin modifies fields in the process information of the execution directly.
  // This function is called in the thread that executes the module. It requests copying
  // the progress to the node and invoking the Modified event of the node in the main thread.
  vtkSlicerCLIExecution* execution = reinterpret_cast<vtkSlicerCLIExecution*>(who);
  execution->RequestNodeModified();
}

//---------------------------------------------------------------------------
void vtkSlicerCLIExecution::RemoveProgressInfoFromProcessOutput(std::string& text)
{
  // remove the embedded XML from the stdout stream
  //
  // Note that itksys::RegularExpression gives begin()/end() as
  // size_types not iterators. So we need to use the version of
  // erase that takes a position and length to erase.
  //
  itksys::RegularExpression filterProgressRegExp("<filter-progress>[^<]*</filter-progress>[ \t\n\r]*");
  while (filterProgressRegExp.find(text))
  {
    text.erase(filterProgressRegExp.start(), filterProgressRegExp.end() - filterProgressRegExp.start());
  }
  itksys::RegularExpression filterStageProgressRegExp("<filter-stage-progress>[^<]*</filter-stage-progress>[ \t\n\r]*");
  while (filterStageProgressRegExp.find(text))
  {
    text.erase(filterStageProgressRegExp.start(), filterStageProgressRegExp.end() - filterStageProgressRegExp.start());
  }
  itksys::RegularExpression filterNameRegExp("<filter-name>[^<]*</filter-name>[ \t\n\r]*");
  while (filterNameRegExp.find(text))
  {
    text.erase(filterNameRegExp.start(), filterNameRegExp.end() - filterNameRegExp.start());
  }
  itksys::RegularExpression filterCommentRegExp("<filter-comment>[^<]*</filter-comment>[ \t\n\r]*");
  while (filterCommentRegExp.find(text))
  {
    text.erase(filterCommentRegExp.start(), filterCommentRegExp.end() - filterCommentRegExp.start());
  }
  itksys::RegularExpression filterTimeRegExp("<filter-time>[^<]*</filter-time>[ \t\n\r]*");
  while (filterTimeRegExp.find(text))
  {
    text.erase(filterTimeRegExp.start(), filterTimeRegExp.end() - filterTimeRegExp.start());
  }
  itksys::RegularExpression filterStartRegExp("<filter-start>[^<]*</filter-start>[ \t\n\r]*");
  while (filterStartRegExp.find(text))
  {
    text.erase(filterStartRegExp.start(), filterStartRegExp.end() - filterStartRegExp.start());
  }
  itksys::RegularExpression filterEndRegExp("<filter-end>[^<]*</filter-end>[ \t\n\r]*");
  while (filterEndRegExp.find(text))
  {
    text.erase(filterEndRegExp.start(), filterEndRegExp.end() - filterEndRegExp.start());
  }
}
