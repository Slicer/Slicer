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

#ifndef __vtkSlicerWeakReference_h
#define __vtkSlicerWeakReference_h

// Slicer includes
#include "vtkSlicerBaseLogicExport.h"

// VTK includes
#include <vtkObject.h>
#include <vtkWeakPointer.h>

/// \brief Weak reference to a VTK object that can be used in Python even while the object is being deleted.
///
/// It is used the same way as vtkWeakReference. The difference is that vtkWeakReference still returns the object
/// in its DeleteEvent observers, when the object has no references anymore. Using the object in Python would add
/// a reference, and releasing that reference would delete the object again, which crashes the application.
class VTK_SLICER_BASE_LOGIC_EXPORT vtkSlicerWeakReference : public vtkObject
{
public:
  static vtkSlicerWeakReference* New();
  vtkTypeMacro(vtkSlicerWeakReference, vtkObject);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// Set the object to refer to. The object is not kept alive.
  void Set(vtkObject* object);

  /// Get the object. Returns nullptr if the object has been deleted or if it is being deleted.
  vtkObject* Get();

protected:
  vtkSlicerWeakReference();
  ~vtkSlicerWeakReference() override;

private:
  vtkSlicerWeakReference(const vtkSlicerWeakReference&) = delete;
  void operator=(const vtkSlicerWeakReference&) = delete;

  vtkWeakPointer<vtkObject> Object;
};

#endif
