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

// Qt includes
#include <QApplication>
#include <QSignalSpy>
#include <QTimer>

// Slicer includes
#include "vtkSlicerConfigure.h"

// CTK includes
#include <ctkCoreTestingMacros.h>

// qMRML includes
#include "qMRMLNodeComboBox.h"
#include "qMRMLWidget.h"

// MRML includes
#include <vtkMRMLNode.h>
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLScene.h>

// VTK includes
#include <vtkNew.h>

// STD includes
#include <iostream>

// Returns true if currentNodeChanged(bool) signal was emitted exactly once and it reported that there is no current node.
bool currentNodeChangedToNoneOnly(const QSignalSpy& spy)
{
  return spy.count() == 1 && !spy.at(0).at(0).toBool();
}

// Test what becomes the current node when the current node is removed
int qMRMLNodeComboBoxTest10(int argc, char* argv[])
{
  qMRMLWidget::preInitializeApplication();
  QApplication app(argc, argv);
  qMRMLWidget::postInitializeApplication();

  vtkNew<vtkMRMLScene> scene;
  const int numberOfNodes = 6;
  vtkMRMLNode* nodes[numberOfNodes] = {};
  for (int i = 0; i < numberOfNodes; ++i)
  {
    vtkNew<vtkMRMLScalarVolumeNode> node;
    nodes[i] = scene->AddNode(node);
  }

  // None is enabled: None must become the current node when the current node is removed
  {
    qMRMLNodeComboBox nodeSelector;
    nodeSelector.setNodeTypes(QStringList("vtkMRMLScalarVolumeNode"));
    nodeSelector.setNoneEnabled(true);
    nodeSelector.setMRMLScene(scene);
    nodeSelector.show();
    CHECK_INT(nodeSelector.nodeCount(), 6);

    nodeSelector.setCurrentNode(nodes[2]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[2]);

    QSignalSpy spy(&nodeSelector, SIGNAL(currentNodeChanged(bool)));

    // Removing a node that is not the current node must not change the current node
    scene->RemoveNode(nodes[0]);
    nodes[0] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 5);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[2]);
    scene->RemoveNode(nodes[5]);
    nodes[5] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 4);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[2]);
    // The signal may be emitted when the index of the current node is changed, but the current node must remain valid
    for (int i = 0; i < spy.count(); ++i)
    {
      CHECK_BOOL(spy.at(i).at(0).toBool(), true);
    }
    spy.clear();

    // Removing the current node (there are nodes both before and after it)
    scene->RemoveNode(nodes[2]);
    nodes[2] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 3);
    CHECK_NULL(nodeSelector.currentNode());
    // The current node must be changed to None directly (without selecting any other node temporarily)
    CHECK_BOOL(currentNodeChangedToNoneOnly(spy), true);
    spy.clear();

    // Removing the last node in the list while it is the current node
    nodeSelector.setCurrentNode(nodes[4]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[4]);
    spy.clear();
    scene->RemoveNode(nodes[4]);
    nodes[4] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 2);
    CHECK_NULL(nodeSelector.currentNode());
    CHECK_BOOL(currentNodeChangedToNoneOnly(spy), true);

    // A node can be selected again after the current node was removed
    nodeSelector.setCurrentNode(nodes[3]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[3]);

    // The current node is not removed from the scene, just it is not displayed in the node selector anymore
    // (it is excluded by an attribute filter)
    spy.clear();
    nodes[1]->SetAttribute("testingAttribute", "a");
    nodeSelector.addAttribute("vtkMRMLScalarVolumeNode", "testingAttribute", "a");
    CHECK_INT(nodeSelector.nodeCount(), 1);
    CHECK_NULL(nodeSelector.currentNode());
    CHECK_BOOL(currentNodeChangedToNoneOnly(spy), true);
    nodeSelector.removeAttribute("vtkMRMLScalarVolumeNode", "testingAttribute");
    CHECK_INT(nodeSelector.nodeCount(), 2);
    CHECK_NULL(nodeSelector.currentNode());

    // Removing the only node
    nodeSelector.setCurrentNode(nodes[1]);
    scene->RemoveNode(nodes[3]);
    nodes[3] = nullptr;
    CHECK_POINTER(nodeSelector.currentNode(), nodes[1]);
    spy.clear();
    scene->RemoveNode(nodes[1]);
    nodes[1] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 0);
    CHECK_NULL(nodeSelector.currentNode());
    CHECK_BOOL(currentNodeChangedToNoneOnly(spy), true);
  }

  // None is not enabled: one of the remaining nodes must become the current node when the current node is removed
  {
    for (int i = 0; i < 3; ++i)
    {
      vtkNew<vtkMRMLScalarVolumeNode> node;
      nodes[i] = scene->AddNode(node);
    }

    qMRMLNodeComboBox nodeSelector;
    nodeSelector.setNodeTypes(QStringList("vtkMRMLScalarVolumeNode"));
    nodeSelector.setNoneEnabled(false);
    nodeSelector.setMRMLScene(scene);
    nodeSelector.show();
    CHECK_INT(nodeSelector.nodeCount(), 3);

    nodeSelector.setCurrentNode(nodes[1]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[1]);

    scene->RemoveNode(nodes[1]);
    nodes[1] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 2);
    vtkMRMLNode* currentNode = nodeSelector.currentNode();
    CHECK_NOT_NULL(currentNode);
    CHECK_BOOL(currentNode == nodes[0] || currentNode == nodes[2], true);

    scene->RemoveNode(nodes[0]);
    nodes[0] = nullptr;
    CHECK_POINTER(nodeSelector.currentNode(), nodes[2]);

    scene->RemoveNode(nodes[2]);
    nodes[2] = nullptr;
    CHECK_INT(nodeSelector.nodeCount(), 0);
    CHECK_NULL(nodeSelector.currentNode());
  }

  // None is enabled: another node can be selected while the removal of the current node is notified
  {
    for (int i = 0; i < 3; ++i)
    {
      vtkNew<vtkMRMLScalarVolumeNode> node;
      nodes[i] = scene->AddNode(node);
    }

    qMRMLNodeComboBox nodeSelector;
    nodeSelector.setNodeTypes(QStringList("vtkMRMLScalarVolumeNode"));
    nodeSelector.setNoneEnabled(true);
    nodeSelector.setMRMLScene(scene);
    nodeSelector.show();
    nodeSelector.setCurrentNode(nodes[1]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[1]);

    vtkMRMLNode* replacementNode = nodes[2];
    QStringList currentNodeIDs;
    auto selectReplacementNode = [&nodeSelector, &currentNodeIDs, replacementNode](const QString& nodeID)
    {
      currentNodeIDs << nodeID;
      if (nodeID.isEmpty())
      {
        nodeSelector.setCurrentNode(replacementNode);
      }
    };
    QMetaObject::Connection connection = QObject::connect(&nodeSelector, &qMRMLNodeComboBox::currentNodeIDChanged, selectReplacementNode);
    scene->RemoveNode(nodes[1]);
    nodes[1] = nullptr;
    CHECK_POINTER(nodeSelector.currentNode(), replacementNode);
    CHECK_BOOL(currentNodeIDs.size() >= 2, true);
    CHECK_BOOL(currentNodeIDs.first().isEmpty(), true);
    CHECK_BOOL(currentNodeIDs.last() == QString(replacementNode->GetID()), true);
    CHECK_INT(currentNodeIDs.count(QString()), 1);

    QObject::disconnect(connection);
    scene->Clear(false);
  }

  // None is enabled: None must become the current node when the scene is cleared
  {
    for (int i = 0; i < 3; ++i)
    {
      vtkNew<vtkMRMLScalarVolumeNode> node;
      nodes[i] = scene->AddNode(node);
    }

    qMRMLNodeComboBox nodeSelector;
    nodeSelector.setNodeTypes(QStringList("vtkMRMLScalarVolumeNode"));
    nodeSelector.setNoneEnabled(true);
    nodeSelector.setMRMLScene(scene);
    nodeSelector.show();
    nodeSelector.setCurrentNode(nodes[1]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[1]);

    scene->Clear(false);
    CHECK_INT(nodeSelector.nodeCount(), 0);
    CHECK_NULL(nodeSelector.currentNode());
  }

  // Current node change is not notified when other nodes are added or removed
  for (bool noneEnabled : { false, true })
  {
    for (int i = 0; i < 4; ++i)
    {
      vtkNew<vtkMRMLScalarVolumeNode> node;
      nodes[i] = scene->AddNode(node);
    }

    qMRMLNodeComboBox nodeSelector;
    nodeSelector.setNodeTypes(QStringList("vtkMRMLScalarVolumeNode"));
    nodeSelector.setNoneEnabled(noneEnabled);
    nodeSelector.setMRMLScene(scene);
    nodeSelector.show();
    nodeSelector.setCurrentNode(nodes[2]);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[2]);

    QSignalSpy currentNodeChangedSpy(&nodeSelector, SIGNAL(currentNodeChanged(bool)));
    QSignalSpy currentNodeIDChangedSpy(&nodeSelector, SIGNAL(currentNodeIDChanged(QString)));
    // Remove a node above the current node
    scene->RemoveNode(nodes[0]);
    // Remove a node below the current node
    scene->RemoveNode(nodes[3]);
    // Add a node
    vtkNew<vtkMRMLScalarVolumeNode> addedNode;
    scene->AddNode(addedNode);
    CHECK_POINTER(nodeSelector.currentNode(), nodes[2]);
    CHECK_INT(currentNodeChangedSpy.count(), 0);
    CHECK_INT(currentNodeIDChangedSpy.count(), 0);

    scene->Clear(false);
    CHECK_NULL(nodeSelector.currentNode());
  }

  if (argc < 2 || QString(argv[1]) != "-I")
  {
    QTimer::singleShot(200, &app, SLOT(quit()));
  }

  return app.exec();
}
