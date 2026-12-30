/*==============================================================================

  Program: 3D Slicer

  Copyright (c) Kitware Inc.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Julien Finet, Kitware Inc.
  and was partially funded by NIH grant 3P41RR013218-12S1

==============================================================================*/

#ifndef __qMRMLNodeComboBox_p_h
#define __qMRMLNodeComboBox_p_h

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Slicer API.  It exists purely as an
// implementation detail.  This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

// CTK includes
#include <ctkPimpl.h>

// qMRML includes
#include "qMRMLNodeComboBox.h"
class QComboBox;
class qMRMLNodeFactory;
class qMRMLSceneModel;

#include "vtkCallbackCommand.h"
#include "vtkSmartPointer.h"
#include "vtkWeakPointer.h"

// -----------------------------------------------------------------------------
class qMRMLNodeComboBoxPrivate
{
  Q_DECLARE_PUBLIC(qMRMLNodeComboBox);

protected:
  qMRMLNodeComboBox* const q_ptr;
  virtual void setModel(QAbstractItemModel* model);

public:
  qMRMLNodeComboBoxPrivate(qMRMLNodeComboBox& object);
  virtual ~qMRMLNodeComboBoxPrivate();
  virtual void init(QAbstractItemModel* model);

  vtkMRMLNode* mrmlNode(int row) const;
  vtkMRMLNode* mrmlNodeFromIndex(const QModelIndex& index) const;
  QModelIndexList indexesFromMRMLNodeID(const QString& nodeID) const;

  // This assumes that the caller has already updated RequestedNodeID and RequestedNode.
  void setCurrentNodeIDInternal(const QString& nodeID);

  void updateDefaultText();
  void updateNoneItem(bool resetRootIndex = true);
  void updateActionItems(bool resetRootIndex = true);
  void updateDelegate(bool force = false);

  // Must be called before rows are inserted into or removed from the model.
  void beginModelRowsChange();

  bool hasPostItem(const QString& name) const;

  static void onMRMLSceneEvent(vtkObject* vtk_obj, unsigned long event, void* client_data, void* call_data);

  QComboBox* ComboBox;
  qMRMLNodeFactory* MRMLNodeFactory;
  qMRMLSceneModel* MRMLSceneModel;
  bool NoneEnabled;
  bool AddEnabled;
  bool RemoveEnabled;
  bool EditEnabled;
  bool RenameEnabled;
  QString InteractionNodeSingletonTag;

  vtkWeakPointer<vtkMRMLScene> MRMLScene;
  vtkSmartPointer<vtkCallbackCommand> CallBack;

  QHash<QString, QString> NodeTypeLabels;

  bool SelectNodeUponCreation;
  QString NoneDisplay;
  bool AutoDefaultText;
  bool SceneSwitchingInProgress{ false };
  // True while rows are inserted into or removed from the model. During this time, current index change
  // is only notified if the current node is different from the last notified node.
  bool ModelRowsChangeInProgress{ false };
  // Only used for comparison, it must not be dereferenced.
  vtkMRMLNode* LastNotifiedCurrentNode{ nullptr };
  QMetaObject::Connection RowsAboutToBeInsertedConnection;

  // Store requested node or ID if setCurrentNode(ID) is called before a scene was set.
  QString RequestedNodeID;
  vtkWeakPointer<vtkMRMLNode> RequestedNode;

  QList<QAction*> UserMenuActions;
};

#endif
