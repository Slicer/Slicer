/*==============================================================================

  Program: 3D Slicer

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

==============================================================================*/

#include "vtkSlicerWeakReference.h"

// vtkAddon includes
#include <vtkAddonTestingMacros.h>

// VTK includes
#include <vtkCallbackCommand.h>
#include <vtkCommand.h>
#include <vtkNew.h>
#include <vtkObject.h>
#include <vtkSmartPointer.h>

namespace
{

struct DeleteEventResult
{
  vtkSlicerWeakReference* Reference = nullptr;
  int Count = 0;
  vtkObject* Object = nullptr;
};

//-----------------------------------------------------------------------------
void onDeleteEvent(vtkObject* vtkNotUsed(caller), unsigned long vtkNotUsed(eventId), void* clientData, void* vtkNotUsed(callData))
{
  DeleteEventResult* result = static_cast<DeleteEventResult*>(clientData);
  result->Count++;
  result->Object = result->Reference->Get();
}

} // namespace

//-----------------------------------------------------------------------------
int vtkSlicerWeakReferenceTest1(int vtkNotUsed(argc), char* vtkNotUsed(argv)[])
{
  vtkNew<vtkSlicerWeakReference> reference;
  CHECK_NULL(reference->Get());

  vtkSmartPointer<vtkObject> object = vtkSmartPointer<vtkObject>::New();
  reference->Set(object);
  CHECK_POINTER(reference->Get(), object.GetPointer());
  // The object is not kept alive
  CHECK_INT(object->GetReferenceCount(), 1);

  DeleteEventResult result;
  result.Reference = reference;
  vtkNew<vtkCallbackCommand> callback;
  callback->SetCallback(onDeleteEvent);
  callback->SetClientData(&result);
  object->AddObserver(vtkCommand::DeleteEvent, callback);

  // DeleteEvent of a live object, for example forwarded from another object
  object->InvokeEvent(vtkCommand::DeleteEvent);
  CHECK_INT(result.Count, 1);
  CHECK_POINTER(result.Object, object.GetPointer());

  // The object is not returned while it is being deleted
  object = nullptr;
  CHECK_INT(result.Count, 2);
  CHECK_NULL(result.Object);
  CHECK_NULL(reference->Get());

  // Referring to another object and to no object
  vtkNew<vtkObject> object2;
  reference->Set(object2);
  CHECK_POINTER(reference->Get(), object2.GetPointer());
  reference->Set(nullptr);
  CHECK_NULL(reference->Get());

  return EXIT_SUCCESS;
}
