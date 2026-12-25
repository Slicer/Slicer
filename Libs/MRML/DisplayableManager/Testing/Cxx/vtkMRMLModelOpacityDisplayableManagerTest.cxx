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

// MRMLDisplayableManager includes
#include <vtkMRMLDisplayableManagerGroup.h>
#include <vtkMRMLModelDisplayableManager.h>

// MRMLLogic includes
#include <vtkMRMLApplicationLogic.h>

// MRML includes
#include <vtkMRMLModelDisplayNode.h>
#include <vtkMRMLModelNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLViewNode.h>

// VTK includes
#include <vtkNew.h>
#include <vtkProp3D.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkSphereSource.h>

// STD includes
#include <iostream>

//----------------------------------------------------------------------------
// A fully transparent model must not be rendered (its actor is hidden),
// and it must be shown again as soon as its opacity is above zero.
int vtkMRMLModelOpacityDisplayableManagerTest(int, char*[])
{
  vtkNew<vtkRenderer> renderer;
  vtkNew<vtkRenderWindow> renderWindow;
  renderWindow->SetSize(200, 200);
  renderWindow->SetMultiSamples(0);
  renderWindow->AddRenderer(renderer);
  vtkNew<vtkRenderWindowInteractor> renderWindowInteractor;
  renderWindow->SetInteractor(renderWindowInteractor);

  vtkNew<vtkMRMLScene> scene;
  vtkNew<vtkMRMLApplicationLogic> applicationLogic;
  applicationLogic->SetMRMLScene(scene);

  vtkNew<vtkMRMLViewNode> viewNode;
  scene->AddNode(viewNode);

  vtkNew<vtkMRMLDisplayableManagerGroup> displayableManagerGroup;
  displayableManagerGroup->SetRenderer(renderer);
  displayableManagerGroup->SetMRMLDisplayableNode(viewNode);

  vtkNew<vtkMRMLModelDisplayableManager> displayableManager;
  displayableManager->SetMRMLApplicationLogic(applicationLogic);
  displayableManagerGroup->AddDisplayableManager(displayableManager);
  displayableManagerGroup->GetInteractor()->Initialize();

  vtkNew<vtkSphereSource> sphereSource;
  sphereSource->Update();
  vtkNew<vtkMRMLModelNode> modelNode;
  modelNode->SetPolyDataConnection(sphereSource->GetOutputPort());
  scene->AddNode(modelNode);

  vtkNew<vtkMRMLModelDisplayNode> modelDisplayNode;
  scene->AddNode(modelDisplayNode);
  modelNode->AddAndObserveDisplayNodeID(modelDisplayNode->GetID());
  renderWindow->Render();

  vtkProp3D* actor = displayableManager->GetActorByID(modelDisplayNode->GetID());
  if (!actor)
  {
    std::cerr << "Line " << __LINE__ << ": no actor for the model display node" << std::endl;
    return EXIT_FAILURE;
  }
  if (!actor->GetVisibility())
  {
    std::cerr << "Line " << __LINE__ << ": an opaque model must be visible" << std::endl;
    return EXIT_FAILURE;
  }

  modelDisplayNode->SetOpacity(0.0);
  renderWindow->Render();
  if (actor->GetVisibility())
  {
    std::cerr << "Line " << __LINE__ << ": a fully transparent model must not be rendered" << std::endl;
    return EXIT_FAILURE;
  }

  modelDisplayNode->SetOpacity(0.5);
  renderWindow->Render();
  if (!actor->GetVisibility())
  {
    std::cerr << "Line " << __LINE__ << ": a translucent model must be visible" << std::endl;
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
