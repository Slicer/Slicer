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

// VTK includes
#include <vtkObjectFactory.h>

vtkStandardNewMacro(vtkSlicerWeakReference);

//----------------------------------------------------------------------------
vtkSlicerWeakReference::vtkSlicerWeakReference() = default;

//----------------------------------------------------------------------------
vtkSlicerWeakReference::~vtkSlicerWeakReference() = default;

//----------------------------------------------------------------------------
void vtkSlicerWeakReference::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
  os << indent << "Object: " << this->Get() << "\n";
}

//----------------------------------------------------------------------------
void vtkSlicerWeakReference::Set(vtkObject* object)
{
  this->Object = object;
}

//----------------------------------------------------------------------------
vtkObject* vtkSlicerWeakReference::Get()
{
  // VTK clears weak pointers only after DeleteEvent observers are called and all observers are removed.
  // There are no references to the object during that time.
  if (!this->Object || this->Object->GetReferenceCount() <= 0)
  {
    return nullptr;
  }
  return this->Object;
}
