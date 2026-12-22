/*==============================================================================

  Program: 3D Slicer

  Copyright (c) Laboratory for Percutaneous Surgery (PerkLab)
  Queen's University, Kingston, ON, Canada. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Csaba Pinter, PerkLab, Queen's University
  and was supported through the Applied Cancer Research Unit program of Cancer Care
  Ontario with funds provided by the Ontario Ministry of Health and Long-Term Care

==============================================================================*/

// Qt includes
#include <QDebug>
#include <QHash>
#include <QMimeData>
#include <QApplication>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QTimer>
#include <QUrl>

// CTK includes
#include <ctkUtils.h>

// MRMLWidgets includes
#include <qMRMLItemModelUtils.h>

// qMRML includes
#include "qMRMLSubjectHierarchyModel_p.h"

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerModuleManager.h>
#include <qSlicerAbstractCoreModule.h>

// MRML includes
#include <vtkMRMLSubjectHierarchyNode.h>
#include <vtkMRMLDisplayableNode.h>
#include <vtkMRMLDisplayNode.h>
#include <vtkMRMLTransformNode.h>
#include <vtkMRMLScene.h>

// Terminologies includes
#include "vtkSlicerTerminologyEntry.h"
#include "vtkSlicerTerminologiesModuleLogic.h"

// Subject Hierarchy includes
#include "vtkSlicerSubjectHierarchyModuleLogic.h"
#include "qSlicerSubjectHierarchyPluginHandler.h"
#include "qSlicerSubjectHierarchyAbstractPlugin.h"
#include "qSlicerSubjectHierarchyDefaultPlugin.h"

//------------------------------------------------------------------------------
qMRMLSubjectHierarchyModelPrivate::qMRMLSubjectHierarchyModelPrivate(qMRMLSubjectHierarchyModel& object)
  : q_ptr(&object)
  , NameColumn(-1)
  , IDColumn(-1)
  , VisibilityColumn(-1)
  , ColorColumn(-1)
  , TransformColumn(-1)
  , DescriptionColumn(-1)
  , NoneEnabled(false)
  , NoneDisplay(qMRMLSubjectHierarchyModel::tr("None"))
  , RebuildPending(false)
  , InsertingItemAddedInBatch(false)
  , RebuildSubjectHierarchyMTime(0)
  , BatchProcessing(false)
  , SuppressExpandRequests(false)
  , SubjectHierarchyNode(nullptr)
  , MRMLScene(nullptr)
  , TerminologiesModuleLogic(nullptr)
  , IsDroppedInside(false)
{
  this->CallBack = vtkSmartPointer<vtkCallbackCommand>::New();
  this->PendingItemModified = -1; // -1 means not updating

  this->HiddenIcon = QIcon(":Icons/VisibleOff.png");
  this->VisibleIcon = QIcon(":Icons/VisibleOn.png");
  this->PartiallyVisibleIcon = QIcon(":Icons/VisiblePartially.png");

  this->UnknownIcon = QIcon(":Icons/Unknown.png");
  this->WarningIcon = QIcon(":Icons/Warning.png");

  this->NoTransformIcon = QIcon(":/Icons/NoTransform.png");
  this->FolderTransformIcon = QIcon(":/Icons/FolderTransform.png");
  this->LinearTransformIcon = QIcon(":/Icons/LinearTransform.png");
  this->DeformableTransformIcon = QIcon(":Icons/DeformableTransform.png");

  this->DelayedItemChangedInvoked = false;

  qRegisterMetaType<QStandardItem*>("QStandardItem*");
}

//------------------------------------------------------------------------------
qMRMLSubjectHierarchyModelPrivate::~qMRMLSubjectHierarchyModelPrivate()
{
  if (this->SubjectHierarchyNode)
  {
    this->SubjectHierarchyNode->RemoveObserver(this->CallBack);
  }
  if (this->MRMLScene)
  {
    this->MRMLScene->RemoveObserver(this->CallBack);
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::init()
{
  Q_Q(qMRMLSubjectHierarchyModel);
  this->CallBack->SetClientData(q);
  this->CallBack->SetCallback(qMRMLSubjectHierarchyModel::onEvent);

  QObject::connect(q, SIGNAL(itemChanged(QStandardItem*)), q, SLOT(onItemChanged(QStandardItem*)));

  // Keep the item ID -> item cache up-to-date. These connections are made before any other
  // connection to the model, therefore the cache is already up-to-date when other objects
  // are notified about row insertion.
  QObject::connect(q,
                   &QAbstractItemModel::rowsInserted,
                   q,
                   [this, q](const QModelIndex& parent, int first, int last)
                   {
                     QStandardItem* parentItem = (parent.isValid() ? q->itemFromIndex(parent) : q->invisibleRootItem());
                     for (int row = first; row <= last; ++row)
                     {
                       this->addToRowCacheRecursively(parentItem->child(row, 0));
                     }
                   });
  QObject::connect(q,
                   &QAbstractItemModel::rowsAboutToBeRemoved,
                   q,
                   [this, q](const QModelIndex& parent, int first, int last)
                   {
                     QStandardItem* parentItem = (parent.isValid() ? q->itemFromIndex(parent) : q->invisibleRootItem());
                     for (int row = first; row <= last; ++row)
                     {
                       this->removeFromRowCacheRecursively(parentItem->child(row, 0));
                     }
                   });

  q->setNameColumn(0);
  q->setDescriptionColumn(1);
  q->setVisibilityColumn(2);
  q->setColorColumn(3);
  q->setTransformColumn(4);
  q->setIDColumn(5);

  q->setHorizontalHeaderLabels(QStringList()                                    //
                               << qMRMLSubjectHierarchyModel::tr("Node")        //
                               << qMRMLSubjectHierarchyModel::tr("Description") //
                               << ""                                            // visibility
                               << ""                                            // color
                               << ""                                            // transform
                               << qMRMLSubjectHierarchyModel::tr("IDs"));

  q->horizontalHeaderItem(q->nameColumn())->setToolTip(qMRMLSubjectHierarchyModel::tr("Node name and type"));
  q->horizontalHeaderItem(q->descriptionColumn())->setToolTip(qMRMLSubjectHierarchyModel::tr("Node description"));
  q->horizontalHeaderItem(q->visibilityColumn())->setToolTip(qMRMLSubjectHierarchyModel::tr("Show/hide branch or node"));
  q->horizontalHeaderItem(q->colorColumn())->setToolTip(qMRMLSubjectHierarchyModel::tr("Node color"));
  q->horizontalHeaderItem(q->transformColumn())->setToolTip(qMRMLSubjectHierarchyModel::tr("Applied transform"));
  q->horizontalHeaderItem(q->idColumn())->setToolTip(qMRMLSubjectHierarchyModel::tr("Node ID"));

  q->horizontalHeaderItem(q->visibilityColumn())->setIcon(QIcon(":/Icons/Small/SlicerVisibleInvisible.png"));
  q->horizontalHeaderItem(q->colorColumn())->setIcon(QIcon(":/Icons/Colors.png"));
  q->horizontalHeaderItem(q->transformColumn())->setIcon(QIcon(":/Icons/Transform.png"));

  // Set visibility icons from model to the default plugin
  qSlicerSubjectHierarchyPluginHandler::instance()->defaultPlugin()->setDefaultVisibilityIcons(this->VisibleIcon, this->HiddenIcon, this->PartiallyVisibleIcon);
}

//------------------------------------------------------------------------------
QString qMRMLSubjectHierarchyModelPrivate::subjectHierarchyItemName(vtkIdType itemID)
{
  if (!this->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return "Error";
  }
  return QString(this->SubjectHierarchyNode->GetItemName(itemID).c_str());
}

//------------------------------------------------------------------------------
QStandardItem* qMRMLSubjectHierarchyModelPrivate::insertSubjectHierarchyItem(vtkIdType itemID, int index)
{
  Q_Q(qMRMLSubjectHierarchyModel);
  QStandardItem* item = q->itemFromSubjectHierarchyItem(itemID);
  if (item)
  {
    // It is possible that the item has been already added if it is the parent of a child item already inserted
    return item;
  }
  vtkIdType parentItemID = q->parentSubjectHierarchyItem(itemID);
  QStandardItem* parentItem = q->itemFromSubjectHierarchyItem(parentItemID);
  if (!parentItem)
  {
    if (!parentItemID)
    {
      qCritical() << Q_FUNC_INFO << ": Unable to get parent for subject hierarchy item with ID " << itemID;
      return nullptr;
    }
    parentItem = q->insertSubjectHierarchyItem(parentItemID);
    if (!parentItem)
    {
      qCritical() << Q_FUNC_INFO << ": Failed to insert parent subject hierarchy item with ID " << parentItemID;
      return nullptr;
    }
  }
  item = q->insertSubjectHierarchyItem(itemID, parentItem, index);
  if (q->itemFromSubjectHierarchyItem(itemID) != item)
  {
    qCritical() << Q_FUNC_INFO << ": Item mismatch when inserting subject hierarchy item with ID " << itemID;
    return nullptr;
  }
  return item;
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModelPrivate::isBatchProcessing() const
{
  if (this->BatchProcessing)
  {
    return true;
  }
  return this->MRMLScene && (this->MRMLScene->IsBatchProcessing() || this->MRMLScene->IsImporting());
}

//------------------------------------------------------------------------------
QList<QStandardItem*> qMRMLSubjectHierarchyModelPrivate::createItemRow(vtkIdType itemID)
{
  Q_Q(qMRMLSubjectHierarchyModel);
  QList<QStandardItem*> items;
  const int columnCount = q->columnCount();
  for (int col = 0; col < columnCount; ++col)
  {
    QStandardItem* newItem = new QStandardItem();
    q->updateItemFromSubjectHierarchyItem(newItem, itemID, col);
    items.append(newItem);
  }
  return items;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::addToRowCacheRecursively(QStandardItem* item)
{
  if (!item)
  {
    return;
  }
  QVariant itemID = item->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
  if (itemID.isValid())
  {
    this->RowCache[itemID.toLongLong()] = item;
  }
  const int rowCount = item->rowCount();
  for (int row = 0; row < rowCount; ++row)
  {
    this->addToRowCacheRecursively(item->child(row, 0));
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::removeFromRowCacheRecursively(QStandardItem* item)
{
  if (!item)
  {
    return;
  }
  QVariant itemID = item->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
  if (itemID.isValid())
  {
    QHash<vtkIdType, QStandardItem*>::iterator rowCacheIt = this->RowCache.find(itemID.toLongLong());
    if (rowCacheIt != this->RowCache.end() && rowCacheIt.value() == item)
    {
      this->RowCache.erase(rowCacheIt);
    }
  }
  const int rowCount = item->rowCount();
  for (int row = 0; row < rowCount; ++row)
  {
    this->removeFromRowCacheRecursively(item->child(row, 0));
  }
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModelPrivate::insertItemAddedInBatch(vtkIdType itemID)
{
  Q_Q(qMRMLSubjectHierarchyModel);
  if (this->InsertingItemAddedInBatch || !this->SubjectHierarchyNode || !q->subjectHierarchySceneItem()
      || this->ItemsAddedInBatch.find(itemID) == this->ItemsAddedInBatch.end())
  {
    return false;
  }
  this->InsertingItemAddedInBatch = true;
  // Ancestors that were added in the batch are inserted as well
  QStandardItem* item = q->insertSubjectHierarchyItem(itemID);
  this->InsertingItemAddedInBatch = false;
  return item != nullptr;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::requestExpandedState(vtkIdType itemID, bool newRow)
{
  Q_Q(qMRMLSubjectHierarchyModel);
  if (this->SuppressExpandRequests || !this->SubjectHierarchyNode)
  {
    return;
  }
  if (this->SubjectHierarchyNode->GetItemExpanded(itemID))
  {
    emit q->requestExpandItem(itemID);
  }
  else if (!newRow)
  {
    emit q->requestCollapseItem(itemID);
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::onItemEventWithoutItemID()
{
  Q_Q(qMRMLSubjectHierarchyModel);
  if (!this->SubjectHierarchyNode || (this->MRMLScene && this->MRMLScene->IsClosing()))
  {
    return;
  }
  if (this->isBatchProcessing())
  {
    this->RebuildPending = true;
    return;
  }
  // Compressed events are invoked one after the other (one for each event type), the model is rebuilt only once
  // (unless the subject hierarchy is changed in the meantime)
  if (this->SubjectHierarchyNode->GetMTime() == this->RebuildSubjectHierarchyMTime)
  {
    return;
  }
  q->rebuildFromSubjectHierarchy();
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModelPrivate::isOutOfSync() const
{
  if (!this->SubjectHierarchyNode)
  {
    return false;
  }
  // The RowCache contains exactly the items that are in the model (including the scene item)
  if (!this->RowCache.contains(this->SubjectHierarchyNode->GetSceneItemID()))
  {
    return true;
  }
  return this->RowCache.size() != this->SubjectHierarchyNode->GetNumberOfItems() + 1;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::validateAfterBatchProcessing()
{
  Q_Q(qMRMLSubjectHierarchyModel);
  if (!this->MRMLScene || this->MRMLScene->IsClosing())
  {
    return;
  }
  if (!this->SubjectHierarchyNode || this->SubjectHierarchyNode->GetScene() != this->MRMLScene)
  {
    // The observed subject hierarchy node has been removed from the scene (or there was none),
    // observe the one in the scene (this rebuilds the model)
    q->setSubjectHierarchyNode(vtkMRMLSubjectHierarchyNode::ResolveSubjectHierarchy(this->MRMLScene));
    return;
  }
  if (!this->RebuildPending && this->isOutOfSync())
  {
    qWarning() << Q_FUNC_INFO << ": subject hierarchy model is out of sync, rebuild it";
    this->RebuildPending = true;
  }
}

//------------------------------------------------------------------------------
vtkSlicerTerminologiesModuleLogic* qMRMLSubjectHierarchyModelPrivate::terminologiesModuleLogic()
{
  if (this->TerminologiesModuleLogic)
  {
    return this->TerminologiesModuleLogic;
  }
  vtkSlicerTerminologiesModuleLogic* terminologiesLogic = vtkSlicerTerminologiesModuleLogic::SafeDownCast(qSlicerCoreApplication::application()->moduleLogic("Terminologies"));
  return terminologiesLogic;
}

//------------------------------------------------------------------------------
qSlicerSubjectHierarchyAbstractPlugin* qMRMLSubjectHierarchyModelPrivate::pluginForReparenting( //
  vtkIdType itemID,
  vtkIdType oldParentID,
  vtkIdType newParentID) const
{
  Q_Q(const qMRMLSubjectHierarchyModel);
  auto shPluginHandler = qSlicerSubjectHierarchyPluginHandler::instance();
  QList<qSlicerSubjectHierarchyAbstractPlugin*> foundPlugins = shPluginHandler->pluginsForReparentingItemInSubjectHierarchy(itemID, newParentID);
  qSlicerSubjectHierarchyAbstractPlugin* selectedPlugin = nullptr;
  if (foundPlugins.size() > 1)
  {
    // Let the user choose a plugin if more than one returned the same non-zero confidence value
    vtkMRMLNode* dataNode = this->SubjectHierarchyNode->GetItemDataNode(itemID);
    QString textToDisplay = QString("Equal confidence number found for more than one subject hierarchy plugin for reparenting.\n\n"
                                    "Select plugin to reparent item\n'%1'\n(type %2)\nParent item: %3")
                              .arg(this->SubjectHierarchyNode->GetItemName(itemID).c_str())
                              .arg(dataNode ? dataNode->GetNodeTagName() : this->SubjectHierarchyNode->GetItemLevel(itemID).c_str())
                              .arg(this->SubjectHierarchyNode->GetItemName(newParentID).c_str());
    selectedPlugin = shPluginHandler->selectPluginFromDialog(textToDisplay, foundPlugins);
  }
  else if (foundPlugins.size() == 1)
  {
    selectedPlugin = foundPlugins[0];
  }
  else
  {
    // Choose default plugin if all registered plugins returned confidence value 0
    selectedPlugin = shPluginHandler->defaultPlugin();
  }

  // If default plugin was chosen to reparent virtual item (an item in a virtual branch), or into a virtual branch,
  // then abort reparenting (it means that the actual owner plugin cannot reparent its own virtual item, so it then
  // cannot be reparented).
  std::string virtualBranchAttr = vtkMRMLSubjectHierarchyConstants::GetSubjectHierarchyVirtualBranchAttributeName();
  if (((!this->SubjectHierarchyNode->GetItemAttribute(newParentID, virtualBranchAttr.c_str()).empty())
       || (!this->SubjectHierarchyNode->GetItemAttribute(oldParentID, virtualBranchAttr.c_str()).empty()))
      && selectedPlugin == shPluginHandler->defaultPlugin())
  {
    qCritical() << Q_FUNC_INFO << ": Failed to reparent virtual item " << this->SubjectHierarchyNode->GetItemName(itemID).c_str() << " under parent "
                << this->SubjectHierarchyNode->GetItemName(newParentID).c_str();
    return nullptr;
  }

  return selectedPlugin;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModelPrivate::completePendingDragAndDropReverts(QMap<vtkIdType, qMRMLSubjectHierarchyModelPrivate::ItemDragInfo>& itemsDragInfo)
{
  Q_Q(qMRMLSubjectHierarchyModel);
  for (auto itemDragInfoIt = itemsDragInfo.begin(); itemDragInfoIt != itemsDragInfo.end();)
  {
    if (!itemDragInfoIt->revert)
    {
      ++itemDragInfoIt;
      continue;
    }

    QStandardItem* draggedShItem = q->itemFromSubjectHierarchyItem(itemDragInfoIt.key());
    QStandardItem* parentItem = q->itemFromSubjectHierarchyItem(itemDragInfoIt->parentItemID);
    if (!draggedShItem || !parentItem)
    {
      // could not revert drag-and-drop
      ++itemDragInfoIt;
      continue;
    }

    QStandardItem* newParentItem = q->itemFromSubjectHierarchyItem(itemDragInfoIt->originalParentItemID);
    if (!newParentItem)
    {
      newParentItem = q->subjectHierarchySceneItem();
      if (!newParentItem)
      {
        // scene is not set yet
        continue;
      }
    }
    // If the item has no parent, then it means it hasn't been put into the hierarchy yet and it will do it automatically
    if (parentItem && parentItem != newParentItem)
    {
      int newIndex = itemDragInfoIt->originalIndexUnderParent;
      if (parentItem != newParentItem || newIndex != draggedShItem->row())
      {
        // Reparent items
        QList<QStandardItem*> children = parentItem->takeRow(draggedShItem->row());
        newParentItem->insertRow(newIndex, children);
      }
    }

    itemDragInfoIt = itemsDragInfo.erase(itemDragInfoIt);
  }
}

//------------------------------------------------------------------------------
// qMRMLSubjectHierarchyModel
//------------------------------------------------------------------------------
qMRMLSubjectHierarchyModel::qMRMLSubjectHierarchyModel(QObject* _parent)
  : QStandardItemModel(_parent)
  , d_ptr(new qMRMLSubjectHierarchyModelPrivate(*this))
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->init();
}

//------------------------------------------------------------------------------
qMRMLSubjectHierarchyModel::qMRMLSubjectHierarchyModel(qMRMLSubjectHierarchyModelPrivate* pimpl, QObject* parent)
  : QStandardItemModel(parent)
  , d_ptr(pimpl)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->init();
}

//------------------------------------------------------------------------------
qMRMLSubjectHierarchyModel::~qMRMLSubjectHierarchyModel() = default;

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setMRMLScene(vtkMRMLScene* scene)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (scene == d->MRMLScene)
  {
    return;
  }

  if (d->MRMLScene)
  {
    d->MRMLScene->RemoveObserver(d->CallBack);
  }

  d->MRMLScene = scene;
  d->BatchProcessing = (scene ? scene->IsBatchProcessing() : false);
  this->setSubjectHierarchyNode(scene ? vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(scene) : nullptr);

  if (scene)
  {
    scene->AddObserver(vtkMRMLScene::EndCloseEvent, d->CallBack);
    scene->AddObserver(vtkMRMLScene::EndImportEvent, d->CallBack);
    scene->AddObserver(vtkMRMLScene::StartBatchProcessEvent, d->CallBack);
    scene->AddObserver(vtkMRMLScene::EndBatchProcessEvent, d->CallBack);
    scene->AddObserver(vtkMRMLScene::NodeRemovedEvent, d->CallBack);
  }
}

//------------------------------------------------------------------------------
vtkMRMLScene* qMRMLSubjectHierarchyModel::mrmlScene() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->MRMLScene;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setSubjectHierarchyNode(vtkMRMLSubjectHierarchyNode* shNode)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (shNode == d->SubjectHierarchyNode)
  {
    return;
  }

  if (d->SubjectHierarchyNode)
  {
    d->SubjectHierarchyNode->RemoveObserver(d->CallBack);
  }

  d->SubjectHierarchyNode = shNode;

  // Remove all items
  const int oldColumnCount = this->columnCount();
  this->removeRows(0, this->rowCount());
  this->setColumnCount(oldColumnCount);

  // Update whole subject hierarchy
  this->rebuildFromSubjectHierarchy();

  if (shNode)
  {
    // Using priority value of -10 in certain observations results in those callbacks being called after
    // those with neutral priorities. Useful to have the plugin handler deal with new items before allowing
    // them to be handled by the model.
    // Same idea for +10, in which case the callback is called first.
    // Modified event is observed to detect changes made without item events (e.g. when the subject hierarchy node
    // is copied), so that the model can be rebuilt when the batch processing ends.
    shNode->AddObserver(vtkCommand::ModifiedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemAddedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemAboutToBeRemovedEvent, d->CallBack, +10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemRemovedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemModifiedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemTransformModifiedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemDisplayModifiedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemReparentedEvent, d->CallBack, -10.0);
    shNode->AddObserver(vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemChildrenReorderedEvent, d->CallBack, -10.0);
  }
}

//------------------------------------------------------------------------------
vtkMRMLSubjectHierarchyNode* qMRMLSubjectHierarchyModel::subjectHierarchyNode() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->SubjectHierarchyNode;
}

//------------------------------------------------------------------------------
QStandardItem* qMRMLSubjectHierarchyModel::subjectHierarchySceneItem() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode || this->maxColumnId() == -1)
  {
    return nullptr;
  }
  const QStandardItem* rootItem = this->invisibleRootItem();
  if (!rootItem)
  {
    return nullptr;
  }
  int count = rootItem->rowCount();
  for (int row = 0; row < count; ++row)
  {
    QStandardItem* child = rootItem->child(row);
    if (!child)
    {
      continue;
    }
    QVariant uid = child->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
    if (uid.userType() == QMetaType::LongLong && uid == d->SubjectHierarchyNode->GetSceneItemID())
    {
      return child;
    }
  }
  return nullptr;
}

//------------------------------------------------------------------------------
QModelIndex qMRMLSubjectHierarchyModel::subjectHierarchySceneIndex() const
{
  QStandardItem* shSceneItem = this->subjectHierarchySceneItem();
  if (shSceneItem == nullptr)
  {
    return QModelIndex();
  }
  return shSceneItem ? shSceneItem->index() : QModelIndex();
}

// -----------------------------------------------------------------------------
vtkIdType qMRMLSubjectHierarchyModel::subjectHierarchyItemFromIndex(const QModelIndex& index) const
{
  return this->subjectHierarchyItemFromItem(this->itemFromIndex(index));
}

//------------------------------------------------------------------------------
vtkIdType qMRMLSubjectHierarchyModel::subjectHierarchyItemFromItem(QStandardItem* item) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode || !item)
  {
    return vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  }
  QVariant shItemID = item->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
  if (!shItemID.isValid())
  {
    return vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  }
  return item->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole).toLongLong();
}
//------------------------------------------------------------------------------
QStandardItem* qMRMLSubjectHierarchyModel::itemFromSubjectHierarchyItem(vtkIdType itemID, int column /*=0*/) const
{
  QModelIndex index = this->indexFromSubjectHierarchyItem(itemID, column);
  QStandardItem* item = this->itemFromIndex(index);
  return item;
}

//------------------------------------------------------------------------------
QModelIndex qMRMLSubjectHierarchyModel::indexFromSubjectHierarchyItem(vtkIdType itemID, int column /*=0*/) const
{
  Q_D(const qMRMLSubjectHierarchyModel);

  QModelIndex itemIndex;
  if (!itemID)
  {
    return itemIndex;
  }

  // The cache contains the item of all the subject hierarchy items that are in the model (it is kept up-to-date
  // from the row insertion/removal signals of the model), therefore if the item is not in the cache then it is
  // not in the model.
  QStandardItem* item = d->RowCache.value(itemID, nullptr);
  if (!item)
  {
    // Items added during batch processing are only inserted in the model when the batch processing ends,
    // but they may be needed earlier (e.g., an observer of node added events selects the new node in a view),
    // therefore such items are inserted on demand.
    if (!const_cast<qMRMLSubjectHierarchyModelPrivate*>(d)->insertItemAddedInBatch(itemID))
    {
      return itemIndex;
    }
    item = d->RowCache.value(itemID, nullptr);
    if (!item)
    {
      return itemIndex;
    }
  }
  itemIndex = item->index();
  if (!itemIndex.isValid() || column == 0)
  {
    // The item is either in the first column or not in the model
    // (e.g., it has been taken out temporarily while reparenting)
    return itemIndex;
  }
  // Add the QModelIndexes from the other columns
  const int row = itemIndex.row();
  QModelIndex nodeParentIndex = itemIndex.parent();
  if (column >= this->columnCount(nodeParentIndex))
  {
    qCritical() << Q_FUNC_INFO << ": Invalid column " << column;
    return QModelIndex();
  }
  return ctk::modelChildIndex(const_cast<qMRMLSubjectHierarchyModel*>(this), nodeParentIndex, row, column);
}

//------------------------------------------------------------------------------
QModelIndexList qMRMLSubjectHierarchyModel::indexes(vtkIdType itemID) const
{
  QModelIndex itemIndex = this->indexFromSubjectHierarchyItem(itemID);
  if (!itemIndex.isValid())
  {
    return QModelIndexList();
  }
  // Add the QModelIndexes from the other columns
  QModelIndexList shItemIndexes;
  shItemIndexes << itemIndex;
  const int row = itemIndex.row();
  QModelIndex shItemParentIndex = itemIndex.parent();
  const int sceneColumnCount = this->columnCount(shItemParentIndex);
  for (int col = 1; col < sceneColumnCount; ++col)
  {
    shItemIndexes << this->index(row, col, shItemParentIndex);
  }
  return shItemIndexes;
}

//------------------------------------------------------------------------------
vtkIdType qMRMLSubjectHierarchyModel::parentSubjectHierarchyItem(vtkIdType itemID) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  }
  return d->SubjectHierarchyNode->GetItemParent(itemID);
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::subjectHierarchyItemIndex(vtkIdType itemID) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return -1;
  }
  int extraItemCount = 0;
  if (d->NoneEnabled && d->SubjectHierarchyNode->GetItemParent(itemID) == d->SubjectHierarchyNode->GetSceneItemID())
  {
    ++extraItemCount;
  }
  return d->SubjectHierarchyNode->GetItemPositionUnderParent(itemID) + extraItemCount;
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::canBeAChild(vtkIdType itemID) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return false;
  }
  // Only the root and invalid item cannot be child
  return (itemID && itemID != d->SubjectHierarchyNode->GetSceneItemID());
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::canBeAParent(vtkIdType itemID) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return false;
  }
  // Only invalid item cannot be parent
  return (bool)itemID;
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::isAncestorItem(vtkIdType child, vtkIdType ancestor) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return false;
  }

  for (; child != vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID; child = d->SubjectHierarchyNode->GetItemParent(child))
  {
    if (child == ancestor)
    {
      return true;
    }
  }
  return false;
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::isAffiliatedItem(vtkIdType itemA, vtkIdType itemB) const
{
  return this->isAncestorItem(itemA, itemB) || this->isAncestorItem(itemB, itemA);
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::reparent(vtkIdType itemID, vtkIdType newParentID)
{
  if (!itemID || !newParentID || newParentID == itemID)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid input";
    return false;
  }

  vtkIdType oldParentID = this->parentSubjectHierarchyItem(itemID);
  if (oldParentID == newParentID)
  {
    return false;
  }

  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return false;
  }

  if (!this->canBeAParent(newParentID))
  {
    qCritical() << Q_FUNC_INFO << ": Target parent (" << d->SubjectHierarchyNode->GetItemName(newParentID).c_str() << ") is not a valid parent!";
    return false;
  }

  // If dropped from within the subject hierarchy tree
  qSlicerSubjectHierarchyAbstractPlugin* selectedPlugin = d->pluginForReparenting(itemID, oldParentID, newParentID);
  if (!selectedPlugin)
  {
    return false;
  }

  // Have the selected plugin reparent the node
  bool successfullyReparentedByPlugin = selectedPlugin->reparentItemInsideSubjectHierarchy(itemID, newParentID);
  if (!successfullyReparentedByPlugin)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to reparent item " << d->SubjectHierarchyNode->GetItemName(itemID).c_str() << " through plugin '"
                << selectedPlugin->name().toUtf8().constData() << "'";
    return false;
  }

  return true;
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::moveToRow(vtkIdType itemID, int newRow)
{
  Q_D(const qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return false;
  }

  if (!itemID || itemID == d->SubjectHierarchyNode->GetSceneItemID())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid input item ID";
    return false;
  }

  vtkIdType parentItemID = this->parentSubjectHierarchyItem(itemID);
  if (!parentItemID)
  {
    qCritical() << Q_FUNC_INFO << ": No parent found for item " << itemID;
    return false;
  }

  // Get item currently next to desired position.
  // If moving item to the last child position then we need to specify vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID as beforeItemID.
  vtkIdType beforeItemID = vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  if (newRow < d->SubjectHierarchyNode->GetNumberOfItemChildren(parentItemID))
  {
    beforeItemID = d->SubjectHierarchyNode->GetItemByPositionUnderParent(parentItemID, newRow);
  }
  if (itemID == beforeItemID)
  {
    return true;
  }

  // Move item to position
  return d->SubjectHierarchyNode->MoveItem(itemID, beforeItemID);
}

//------------------------------------------------------------------------------
QMimeData* qMRMLSubjectHierarchyModel::mimeData(const QModelIndexList& indexes) const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  d->DraggedSubjectHierarchyItems.clear();
  const_cast<qMRMLSubjectHierarchyModelPrivate*>(d)->IsDroppedInside = false;
  if (!indexes.size())
  {
    return nullptr;
  }
  QList<QUrl> selectedShItemUrls;
  QModelIndexList allColumnsIndexes;
  for (const QModelIndex& index : indexes)
  {
    QModelIndex parent = index.parent();
    for (int column = 0; column < this->columnCount(parent); ++column)
    {
      allColumnsIndexes << this->index(index.row(), column, parent);
    }
    if (index.column() == 0) // Prevent duplicate IDs
    {
      vtkIdType itemId = this->subjectHierarchyItemFromIndex(index);
      d->DraggedSubjectHierarchyItems << itemId;
      QString urlString = QString("mrml://scene/subjecthierarchy/item?id=%1").arg(itemId);
      selectedShItemUrls.push_back(QUrl(urlString));
    }
  }
  // Remove duplicates (mixes up order of items)
  allColumnsIndexes = QSet<QModelIndex>(allColumnsIndexes.begin(), allColumnsIndexes.end()).values();

  QMimeData* mimeData = this->QStandardItemModel::mimeData(allColumnsIndexes);
  mimeData->setUrls(selectedShItemUrls);

  return mimeData;
}

//------------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent)
{
  Q_D(qMRMLSubjectHierarchyModel);
  Q_UNUSED(column);
  // Prevent dropping above the None item
  if (d->NoneEnabled && row == 0 && parent == this->subjectHierarchySceneIndex())
  {
    return false;
  }
  // We want to do drag&drop only into the first item of a line (and not on a random column)
  d->IsDroppedInside = true;
  bool res = this->Superclass::dropMimeData(data, action, row, 0, parent.sibling(parent.row(), 0));
  return res;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::rebuildFromSubjectHierarchy()
{
  Q_D(qMRMLSubjectHierarchyModel);

  d->RebuildPending = false;
  d->PendingItemUpdates.clear();
  d->ItemsAddedInBatch.clear();
  d->RowCache.clear();
  d->RebuildSubjectHierarchyMTime = (d->SubjectHierarchyNode ? d->SubjectHierarchyNode->GetMTime() : 0);

  // Enabled so it can be interacted with
  this->invisibleRootItem()->setFlags(Qt::ItemIsEnabled);

  if (!d->SubjectHierarchyNode)
  {
    // Remove all items
    const int oldColumnCount = this->columnCount();
    this->removeRows(0, this->rowCount());
    this->setColumnCount(oldColumnCount);
    return;
  }
  else if (!this->subjectHierarchySceneItem())
  {
    // No subject hierarchy root item has been created yet, but the subject hierarchy
    // node is valid, so we need to create a scene item
    vtkIdType sceneItemID = d->SubjectHierarchyNode->GetSceneItemID();
    QList<QStandardItem*> sceneItems;
    QStandardItem* sceneItem = new QStandardItem();
    sceneItem->setFlags(Qt::ItemIsDropEnabled | Qt::ItemIsEnabled);
    sceneItem->setText("Scene");
    sceneItem->setData(sceneItemID, qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
    sceneItems << sceneItem;
    for (int i = 1; i < this->columnCount(); ++i)
    {
      QStandardItem* sceneOtherColumn = new QStandardItem();
      sceneOtherColumn->setFlags(Qt::NoItemFlags);
      sceneItems << sceneOtherColumn;
    }
    sceneItem->setColumnCount(this->columnCount());

    // The scene item is added to the RowCache when the row is inserted
    this->insertRow(0, sceneItems);
  }
  else
  {
    // Update the scene item ID in case subject hierarchy node has changed
    QStandardItem* sceneItem = this->subjectHierarchySceneItem();
    sceneItem->setData(QVariant::fromValue(d->SubjectHierarchyNode->GetSceneItemID()), qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
    d->RowCache[d->SubjectHierarchyNode->GetSceneItemID()] = sceneItem;
  }

  if (!this->subjectHierarchySceneItem())
  {
    qCritical() << Q_FUNC_INFO << ": Failed to create subject hierarchy scene item";
    return;
  }

  // Remove rows before populating
  this->subjectHierarchySceneItem()->removeRows(0, this->subjectHierarchySceneItem()->rowCount());

  // Insert None item on top if enabled
  if (d->NoneEnabled)
  {
    QList<QStandardItem*> items;
    for (int col = 0; col < this->columnCount(); ++col)
    {
      QStandardItem* newItem = new QStandardItem();
      newItem->setData(d->extraItemIdentifier(), Qt::WhatsThisRole);
      if (col == this->nameColumn())
      {
        newItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        newItem->setText(d->NoneDisplay);
        newItem->setToolTip("Indicate empty selection");
      }
      else
      {
        newItem->setFlags(Qt::NoItemFlags);
      }
      items.append(newItem);
    }
    this->subjectHierarchySceneItem()->insertRow(0, items);
  }

  // Populate subject hierarchy with the items.
  // All the model items are created detached from the model, children are appended to their (detached) parent item,
  // and only the top-level rows are inserted in the model, in a single step. Inserting the items one by one
  // would make the proxy models and views process each insertion separately (which takes a very long
  // time for large scenes, especially with the many expand/collapse requests interleaved).
  const vtkIdType sceneItemID = d->SubjectHierarchyNode->GetSceneItemID();
  std::vector<vtkIdType> allItemIDs;
  // Items are returned in depth-first order (parents before their children, siblings in the order they are in
  // the subject hierarchy), therefore appending each item to its parent results in the correct order.
  d->SubjectHierarchyNode->GetItemChildren(sceneItemID, allItemIDs, true);
  QHash<vtkIdType, QStandardItem*> createdItems; // column 0 item of each created row
  QList<QList<QStandardItem*>> topLevelRows;     // rows of the direct children of the scene item
  {
    // Expand/collapse requests are emitted after the items are inserted in the model (see below)
    d->SuppressExpandRequests = true;
    for (const vtkIdType itemID : allItemIDs)
    {
      if (createdItems.contains(itemID))
      {
        continue;
      }
      QList<QStandardItem*> row = d->createItemRow(itemID);
      createdItems[itemID] = row[0];
      vtkIdType parentItemID = d->SubjectHierarchyNode->GetItemParent(itemID);
      QStandardItem* parentItem = (parentItemID == sceneItemID ? nullptr : createdItems.value(parentItemID, nullptr));
      if (parentItem)
      {
        // Parent item is not in the model yet, therefore no signals are emitted
        parentItem->appendRow(row);
      }
      else
      {
        topLevelRows << row;
      }
    }
    d->SuppressExpandRequests = false;
  }

  // Insert the top-level rows (with all their children) in the model in one step.
  // The items are added to the RowCache from the rowsInserted signal.
  QStandardItem* sceneItem = this->subjectHierarchySceneItem();
  qMRMLItemModelUtils::insertRows(sceneItem, sceneItem->rowCount(), topLevelRows);

  // Update expanded states in the views (expand requests could not be processed while creating the items,
  // as the items were not in the model yet)
  for (const vtkIdType itemID : allItemIDs)
  {
    d->requestExpandedState(itemID, true);
  }

  emit subjectHierarchyUpdated();
}

//------------------------------------------------------------------------------
QStandardItem* qMRMLSubjectHierarchyModel::insertSubjectHierarchyItem(vtkIdType itemID)
{
  Q_D(qMRMLSubjectHierarchyModel);
  int itemPositionUnderParentInModel = -1;

  // When reparenting an item, there may be temporary items in the model in the parent, above the new item.
  // Therefore, child index in the subject hierarchy node may not be the same as the child index in the model.
  // Instead of simply getting the child position from the subject hierarchy node, it is more robust to
  // get the model index of the previous sibling and increment that by one to get the insertion position in the model.
  int previousItemIndexInShNode = this->subjectHierarchyItemIndex(itemID) - 1;
  if (previousItemIndexInShNode >= 0)
  {
    vtkIdType parentID = d->SubjectHierarchyNode->GetItemParent(itemID);
    vtkIdType previousItemID = d->SubjectHierarchyNode->GetItemByPositionUnderParent(parentID, previousItemIndexInShNode);
    if (previousItemID != vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
    {
      // Get the index of the previous item in the model
      QStandardItem* previousItem = this->itemFromSubjectHierarchyItem(previousItemID);
      if (previousItem)
      {
        // Get the index of the previous item in the model and increment it by one to get the insertion position
        itemPositionUnderParentInModel = previousItem->row() + 1;
      }
    }
  }

  return d->insertSubjectHierarchyItem(itemID, itemPositionUnderParentInModel);
}

//------------------------------------------------------------------------------
QStandardItem* qMRMLSubjectHierarchyModel::insertSubjectHierarchyItem(vtkIdType itemID, QStandardItem* parent, int row /*=-1*/)
{
  Q_D(qMRMLSubjectHierarchyModel);

  if (!parent)
  {
    // The scene is inserted individually, and the other items must always have a valid parent (if not other then the scene)
    qCritical() << Q_FUNC_INFO << ": Invalid parent to inserted subject hierarchy item with ID " << itemID;
    return nullptr;
  }

  // Expand/collapse requests cannot be processed by the views before the item is inserted,
  // the request is emitted after insertion (see below)
  const bool wereExpandRequestsSuppressed = d->SuppressExpandRequests;
  d->SuppressExpandRequests = true;
  QList<QStandardItem*> items = d->createItemRow(itemID);
  d->SuppressExpandRequests = wereExpandRequestsSuppressed;

  // The item is added to the RowCache from the rowsInserted signal, before any other object
  // (e.g., a custom widget) is notified about the row insertion
  if (row >= 0)
  {
    parent->insertRow(row, items);
  }
  else
  {
    parent->appendRow(items);
  }

  // Update expanded state in the views
  d->requestExpandedState(itemID, true);

  return items[0];
}

//------------------------------------------------------------------------------
QFlags<Qt::ItemFlag> qMRMLSubjectHierarchyModel::subjectHierarchyItemFlags(vtkIdType itemID, int column) const
{
  Q_D(const qMRMLSubjectHierarchyModel);

  QFlags<Qt::ItemFlag> flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;

  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return flags;
  }

  if (column == this->nameColumn() || column == this->descriptionColumn())
  {
    flags |= Qt::ItemIsEditable;
  }

  if (this->canBeAChild(itemID))
  {
    flags |= Qt::ItemIsDragEnabled;
  }
  if (this->canBeAParent(itemID))
  {
    flags |= Qt::ItemIsDropEnabled;
  }

  // Drop is also enabled for virtual branches.
  // (a virtual branch is a branch where the children items do not correspond to actual MRML data nodes,
  // but to implicit items contained by the parent MRML node, e.g. in case of Markups or Segmentations)
  if (d->SubjectHierarchyNode->HasItemAttribute(itemID, vtkMRMLSubjectHierarchyConstants::GetSubjectHierarchyVirtualBranchAttributeName()))
  {
    flags |= Qt::ItemIsDropEnabled;
  }
  // Along the same logic, drop is not enabled to children nodes in virtual branches
  vtkIdType parentItemID = d->SubjectHierarchyNode->GetItemParent(itemID);
  if (parentItemID && d->SubjectHierarchyNode->HasItemAttribute(parentItemID, vtkMRMLSubjectHierarchyConstants::GetSubjectHierarchyVirtualBranchAttributeName()))
  {
    flags &= ~Qt::ItemIsDropEnabled;
  }

  return flags;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::updateItemFromSubjectHierarchyItem(QStandardItem* item, vtkIdType shItemID, int column)
{
  Q_D(qMRMLSubjectHierarchyModel);

  if (item->data(Qt::WhatsThisRole).toString() == d->extraItemIdentifier())
  {
    return;
  }

  // We are going to make potentially multiple changes to the item. We want to refresh
  // the subject hierarchy item only once, so we "block" the updates in onItemChanged().
  d->PendingItemModified = 0;
  item->setFlags(this->subjectHierarchyItemFlags(shItemID, column));

  // Set ID
  bool blocked = this->blockSignals(true);
  item->setData(shItemID, qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
  this->blockSignals(blocked);

  // Update item data for the current column
  this->updateItemDataFromSubjectHierarchyItem(item, shItemID, column);

  bool itemChanged = (d->PendingItemModified > 0);
  d->PendingItemModified = -1;

  if (this->canBeAChild(shItemID))
  {
    QStandardItem* parentItem = item->parent();
    QStandardItem* newParentItem = this->itemFromSubjectHierarchyItem(this->parentSubjectHierarchyItem(shItemID));
    if (!newParentItem)
    {
      newParentItem = this->subjectHierarchySceneItem();
    }
    // If the item has no parent, then it means it hasn't been put into the hierarchy yet and it will do it automatically
    if (parentItem && parentItem != newParentItem)
    {
      int newIndex = this->subjectHierarchyItemIndex(shItemID);
      if ((newParentItem != nullptr) && (parentItem != newParentItem || newIndex != item->row()))
      {
        // Reparent items
        QList<QStandardItem*> children = parentItem->takeRow(item->row());
        newParentItem->insertRow(newIndex, children);
        // Views lose the expanded state of the moved items (the model indexes are invalidated when the row
        // is taken out of the model, so the moved rows are collapsed), therefore the expanded state is requested
        // again for the whole branch
        if (!d->SuppressExpandRequests)
        {
          d->requestExpandedState(shItemID, true);
          std::vector<vtkIdType> childItemIDs;
          d->SubjectHierarchyNode->GetItemChildren(shItemID, childItemIDs, true);
          for (const vtkIdType childItemID : childItemIDs)
          {
            d->requestExpandedState(childItemID, true);
          }
        }
      }
    }
  }
  if (itemChanged)
  {
    this->onItemChanged(item);
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::updateItemDataFromSubjectHierarchyItem(QStandardItem* item, vtkIdType shItemID, int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return;
  }
  if (!item)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid item";
    return;
  }
  if (shItemID == d->SubjectHierarchyNode->GetSceneItemID())
  {
    return;
  }

  qSlicerSubjectHierarchyAbstractPlugin* ownerPlugin = nullptr;
  if (!d->SubjectHierarchyNode->GetItemOwnerPluginName(shItemID).empty())
  {
    ownerPlugin = qSlicerSubjectHierarchyPluginHandler::instance()->getOwnerPluginForSubjectHierarchyItem(shItemID);
    if (!ownerPlugin)
    {
      if (column == this->nameColumn())
      {
        item->setText(d->subjectHierarchyItemName(shItemID));
        item->setToolTip(tr("No subject hierarchy role assigned! Please report error"));
        if (item->icon().cacheKey() != d->WarningIcon.cacheKey()) // Only set if it changed (https://bugreports.qt-project.org/browse/QTBUG-20248)
        {
          item->setIcon(d->WarningIcon);
        }
      }
      return;
    }
  }
  else
  {
    qDebug() << Q_FUNC_INFO << ": No owner plugin for subject hierarchy item '" << d->subjectHierarchyItemName(shItemID);

    // Owner plugin name is not set for subject hierarchy item. Show it as a regular node
    if (column == this->nameColumn())
    {
      item->setText(QString(d->SubjectHierarchyNode->GetItemName(shItemID).c_str()));
      if (item->icon().cacheKey() != d->UnknownIcon.cacheKey()) // Only set if it changed (https://bugreports.qt-project.org/browse/QTBUG-20248)
      {
        item->setIcon(d->UnknownIcon);
      }
    }
    if (column == this->idColumn())
    {
      vtkMRMLNode* dataNode = d->SubjectHierarchyNode->GetItemDataNode(shItemID);
      if (dataNode)
      {
        item->setText(QString(dataNode->GetID()));
      }
    }
    return;
  }

  // Owner plugin exists, show information normally

  // Name column
  if (column == this->nameColumn())
  {
    item->setText(ownerPlugin->displayedItemName(shItemID));
    item->setToolTip(ownerPlugin->tooltip(shItemID));

    // Have owner plugin set the icon
    QIcon icon = ownerPlugin->icon(shItemID);
    if (!icon.isNull())
    {
      if (item->icon().cacheKey() != icon.cacheKey()) // Only set if it changed (https://bugreports.qt-project.org/browse/QTBUG-20248)
      {
        item->setIcon(icon);
      }
    }
    else if (item->icon().cacheKey() != d->UnknownIcon.cacheKey()) // Only set if it changed (https://bugreports.qt-project.org/browse/QTBUG-20248)
    {
      item->setIcon(d->UnknownIcon);
    }

    // Set expanded state (in the name column so that it is only processed once for each item).
    // The state is only requested if it has changed since the last request, because each request makes the views
    // update their layout. The requested state is stored without notifying the views (it is internal data).
    const bool expanded = d->SubjectHierarchyNode->GetItemExpanded(shItemID);
    const QVariant requestedExpanded = item->data(ExpandedStateRequestedRole);
    if (!requestedExpanded.isValid() || requestedExpanded.toBool() != expanded)
    {
      const bool wasBlocked = this->blockSignals(true);
      item->setData(expanded, ExpandedStateRequestedRole);
      this->blockSignals(wasBlocked);
      // If the row is being created (expand requests are suppressed) then the state is requested after
      // the row is inserted in the model
      d->requestExpandedState(shItemID, false);
    }
  }
  // Description column
  if (column == this->descriptionColumn())
  {
    vtkMRMLNode* dataNode = d->SubjectHierarchyNode->GetItemDataNode(shItemID);
    if (dataNode)
    {
      item->setText(QString(dataNode->GetDescription()));
    }
  }
  // ID column
  if (column == this->idColumn())
  {
    vtkMRMLNode* dataNode = d->SubjectHierarchyNode->GetItemDataNode(shItemID);
    if (dataNode)
    {
      item->setText(QString(dataNode->GetID()));
    }
  }
  // Visibility column
  if (column == this->visibilityColumn())
  {
    // Have owner plugin give the visibility state and icon
    int visible = ownerPlugin->getDisplayVisibility(shItemID);
    QIcon visibilityIcon = ownerPlugin->visibilityIcon(visible);

    // Check if any ancestor item has visibility turned off; if so the item's own
    // visibility setting has no effect and the icon should be grayed out.
    bool parentVisible = true;
    {
      vtkIdType parentID = d->SubjectHierarchyNode->GetItemParent(shItemID);
      vtkIdType sceneItemID = d->SubjectHierarchyNode->GetSceneItemID();
      while (parentID != vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID && parentID != sceneItemID)
      {
        qSlicerSubjectHierarchyAbstractPlugin* parentPlugin = qSlicerSubjectHierarchyPluginHandler::instance()->getOwnerPluginForSubjectHierarchyItem(parentID);
        if (parentPlugin && parentPlugin->getDisplayVisibility(parentID) == 0)
        {
          parentVisible = false;
          break;
        }
        parentID = d->SubjectHierarchyNode->GetItemParent(parentID);
      }
    }

    // It should be fine to set the icon even if it is the same, but due
    // to a bug in Qt (http://bugreports.qt.nokia.com/browse/QTBUG-20248),
    // it would fire a superfluous itemChanged() signal.
    if (item->data(VisibilityRole).isNull() || item->data(VisibilityRole).toInt() != visible || item->data(ParentVisibilityRole).isNull()
        || item->data(ParentVisibilityRole).toBool() != parentVisible)
    {
      item->setData(visible, VisibilityRole);
      item->setData(parentVisible, ParentVisibilityRole);
      if (!visibilityIcon.isNull())
      {
        if (!parentVisible)
        {
          // The default plugin caches these icons; other plugins fall back to the plain icon.
          QIcon parentHiddenIcon = ownerPlugin->visibilityIconWithParentHidden(visible);
          item->setData(!parentHiddenIcon.isNull() ? parentHiddenIcon : visibilityIcon, VisibilityIconRole);
        }
        else
        {
          item->setData(visibilityIcon, VisibilityIconRole);
        }
      }
    }
  }
  // Color column
  if (column == this->colorColumn())
  {
    // Get color and terminology metadata from owner plugin
    qSlicerTerminologyMetadata terminologyMetadata;
    QColor color = ownerPlugin->getDisplayColor(shItemID, terminologyMetadata);

    if (terminologyMetadata.hasTerminology())
    {
      item->setData(terminologyMetadata.terminology(), qMRMLSubjectHierarchyModel::TerminologyRole);
    }
    if (terminologyMetadata.hasDefaultTerminology())
    {
      item->setData(terminologyMetadata.defaultTerminology(), qMRMLSubjectHierarchyModel::DefaultTerminologyRole);
    }
    if (terminologyMetadata.hasName())
    {
      item->setData(terminologyMetadata.name(), qMRMLSubjectHierarchyModel::NameRole);
    }
    if (terminologyMetadata.hasNameAutoGenerated())
    {
      item->setData(terminologyMetadata.nameAutoGenerated(), qMRMLSubjectHierarchyModel::NameAutoGeneratedRole);
    }
    if (terminologyMetadata.hasColorAutoGenerated())
    {
      item->setData(terminologyMetadata.colorAutoGenerated(), qMRMLSubjectHierarchyModel::ColorAutoGeneratedRole);
    }

    QColor generatedColor = terminologyMetadata.hasGeneratedColor() ? terminologyMetadata.generatedColor() : QColor();
    if (!generatedColor.isValid())
    {
      generatedColor = color;
    }
    item->setData(generatedColor, qMRMLSubjectHierarchyModel::GeneratedColorRole);

    item->setData(color, ColorRole);

    // Assemble and set tooltip
    vtkNew<vtkSlicerTerminologyEntry> terminologyEntry;
    std::string terminologyStr = item->data(qMRMLSubjectHierarchyModel::TerminologyRole).toString().toStdString();
    vtkSlicerTerminologiesModuleLogic::DeserializeTerminologyEntry(terminologyStr, terminologyEntry);
    item->setToolTip(QString::fromStdString(vtkSlicerTerminologiesModuleLogic::GetInfoStringFromTerminologyEntry(terminologyEntry)));
  }
  // Transform column
  if (column == this->transformColumn())
  {
    if (item->data(Qt::WhatsThisRole).toString().isEmpty())
    {
      item->setData("Transform", Qt::WhatsThisRole);
    }

    QIcon icon;
    vtkMRMLNode* dataNode = d->SubjectHierarchyNode->GetItemDataNode(shItemID);
    vtkMRMLTransformableNode* transformableNode = vtkMRMLTransformableNode::SafeDownCast(dataNode);
    if (transformableNode)
    {
      icon = d->NoTransformIcon;
      vtkMRMLTransformNode* parentTransformNode = (transformableNode->GetParentTransformNode() ? transformableNode->GetParentTransformNode() : nullptr);
      QString transformNodeId(parentTransformNode ? parentTransformNode->GetID() : "");
      QString transformNodeName(parentTransformNode ? parentTransformNode->GetName() : "");
      // Only change item if the transform itself changed
      if (item->data().toString().compare(transformNodeId))
      {
        item->setData(transformNodeId, TransformIDRole);
        item->setToolTip(parentTransformNode ? tr("%1 (%2)").arg(parentTransformNode->GetName()).arg(parentTransformNode->GetID()) : "");
        if (parentTransformNode)
        {
          icon = (parentTransformNode->IsLinear() ? d->LinearTransformIcon : d->DeformableTransformIcon);
        }
      }
    }
    else if (d->SubjectHierarchyNode->GetNumberOfItemChildren(shItemID, true))
    {
      icon = d->FolderTransformIcon;
      item->setToolTip(tr("Apply transform to children"));
    }
    else
    {
      item->setToolTip(tr("This node is not transformable"));
    }
    if (item->icon().cacheKey() != icon.cacheKey()) // Only set if it changed (https://bugreports.qt-project.org/browse/QTBUG-20248)
    {
      item->setIcon(icon);
    }
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::updateSubjectHierarchyItemFromItem(vtkIdType shItemID, QStandardItem* item)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (!item)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid item";
    return;
  }
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return;
  }

  // int wasModifying = node->StartModify(); //TODO: Add feature to item if there are performance issues
  this->updateSubjectHierarchyItemFromItemData(shItemID, item);
  // node->EndModify(wasModifying);

  // the following only applies to tree hierarchies
  if (!this->canBeAChild(shItemID))
  {
    return;
  }

  Q_ASSERT(shItemID != this->subjectHierarchyItemFromItem(item->parent()));

  QStandardItem* parentItem = item->parent();
  int columnCount = parentItem ? parentItem->columnCount() : 0;
  // Don't do the following if the row is not complete (reparenting an incomplete row might lead to errors;
  // if there is no child yet for a given column, it will get there next time updateNodeFromItem is called).
  // updateNodeFromItem is called for every item drag&dropped (we ensure that all the indexes of the row are
  // reparented when entering the d&d function)
  for (int col = 0; col < columnCount; ++col)
  {
    if (parentItem->child(item->row(), col) == nullptr)
    {
      return;
    }
  }

  // Set item parent
  vtkIdType parentItemID = this->subjectHierarchyItemFromItem(parentItem);
  if (this->parentSubjectHierarchyItem(shItemID) != parentItemID)
  {
    // Parent changed, need to reparent the subject hierarchy item in the node
    emit aboutToReparentByDragAndDrop(shItemID, parentItemID);
    if (this->reparent(shItemID, parentItemID))
    {
      emit reparentedByDragAndDrop(shItemID, parentItemID);
      emit requestExpandItem(parentItemID);
    }
    else
    {
      this->updateItemFromSubjectHierarchyItem(item, shItemID, item->column());
    }
  }

  // Set item position within parent
  if (this->subjectHierarchyItemIndex(shItemID) != item->row())
  {
    // Moved within parent, need to re-order subject hierarchy item in the node
    int oldRow = this->subjectHierarchyItemIndex(shItemID);
    int newRow = item->row();
    // When moving down, the item before which this item needs to be inserted was one row down
    int insertBeforeRow = (newRow > oldRow ? newRow + 1 : newRow);
    const int numberOfChildren = d->SubjectHierarchyNode->GetNumberOfItemChildren(parentItemID);
    if (insertBeforeRow > numberOfChildren)
    {
      insertBeforeRow = numberOfChildren;
    }
    if (!this->moveToRow(shItemID, insertBeforeRow))
    {
      this->updateItemFromSubjectHierarchyItem(item, shItemID, item->column());
    }
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::updateSubjectHierarchyItemFromItemData(vtkIdType shItemID, QStandardItem* item)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return;
  }
  if (!item)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid item";
    return;
  }

  qSlicerSubjectHierarchyAbstractPlugin* ownerPlugin = qSlicerSubjectHierarchyPluginHandler::instance()->getOwnerPluginForSubjectHierarchyItem(shItemID);

  // Name column
  if (item->column() == this->nameColumn())
  {
    // This call renames associated data node if any
    d->SubjectHierarchyNode->SetItemName(shItemID, item->text().toUtf8().constData());
  }
  // Description column
  if (item->column() == this->descriptionColumn())
  {
    std::string newDescriptionStr = item->text().toUtf8().constData();
    vtkMRMLNode* dataNode = vtkMRMLNode::SafeDownCast(d->SubjectHierarchyNode->GetItemDataNode(shItemID));
    if (!dataNode)
    {
      return;
    }
    if (dataNode->GetDescription() && newDescriptionStr.compare(dataNode->GetDescription()))
    {
      dataNode->SetDescription(newDescriptionStr.c_str());
    }
  }
  // Visibility column
  if (item->column() == this->visibilityColumn() && !item->data(VisibilityRole).isNull())
  {
    int visible = item->data(VisibilityRole).toInt();
    if (visible > -1 && visible != ownerPlugin->getDisplayVisibility(shItemID))
    {
      // Have owner plugin set the display visibility
      ownerPlugin->setDisplayVisibility(shItemID, visible);
    }
  }
  // Color column
  if (item->column() == this->colorColumn())
  {
    QColor color = item->data(ColorRole).value<QColor>();
    QString terminologyString = item->data(qMRMLSubjectHierarchyModel::TerminologyRole).toString();
    // Invalid color can happen when the item hasn't been initialized yet
    if (color.isValid())
    {
      // Get color and terminology metadata from owner plugin
      qSlicerTerminologyMetadata terminologyMetadata;
      QColor oldColor = ownerPlugin->getDisplayColor(shItemID, terminologyMetadata);
      QString oldTerminologyString = terminologyMetadata.terminology();
      QString oldNameFromColorItem = terminologyMetadata.name();
      bool oldNameAutoGenerated = terminologyMetadata.nameAutoGenerated();
      bool oldColorAutoGenerated = terminologyMetadata.colorAutoGenerated();
      QColor oldGeneratedColor = terminologyMetadata.generatedColor();

      QString nameFromColorItem = item->data(qMRMLSubjectHierarchyModel::NameRole).toString();
      bool nameAutoGenerated = item->data(qMRMLSubjectHierarchyModel::NameAutoGeneratedRole).toBool();
      bool colorAutoGenerated = item->data(qMRMLSubjectHierarchyModel::ColorAutoGeneratedRole).toBool();
      QColor generatedColor = item->data(qMRMLSubjectHierarchyModel::GeneratedColorRole).value<QColor>();

      bool terminologyMetadataChanged = (oldTerminologyString != terminologyString)      //
                                        || (oldNameFromColorItem != nameFromColorItem)   //
                                        || (oldNameAutoGenerated != nameAutoGenerated)   //
                                        || (oldColorAutoGenerated != colorAutoGenerated) //
                                        || (oldGeneratedColor != generatedColor);

      if (oldColor != color || terminologyMetadataChanged)
      {
        // Get terminology metadata
        terminologyMetadata.setTerminology(terminologyString);
        terminologyMetadata.setName(nameFromColorItem);
        terminologyMetadata.setNameAutoGenerated(nameAutoGenerated);
        terminologyMetadata.setColorAutoGenerated(colorAutoGenerated);
        terminologyMetadata.setGeneratedColor(generatedColor);

        // Have owner plugin set the color
        ownerPlugin->setDisplayColor(shItemID, color, terminologyMetadata);
      }
    }

    QString defaultTerminologyString = item->data(qMRMLSubjectHierarchyModel::DefaultTerminologyRole).toString();
    if (!defaultTerminologyString.isEmpty())
    {
      vtkMRMLNode* dataNode = vtkMRMLNode::SafeDownCast(d->SubjectHierarchyNode->GetItemDataNode(shItemID));
      if (dataNode)
      {
        vtkSlicerTerminologiesModuleLogic::SetDefaultTerminologyEntryAsString(dataNode, defaultTerminologyString.toStdString());
      }
    }
  }
  // Transform column
  if (item->column() == this->transformColumn())
  {
    QVariant transformIdData = item->data(TransformIDRole);
    std::string newParentTransformNodeIdStr = transformIdData.toString().toUtf8().constData();
    vtkMRMLTransformNode* newParentTransformNode = vtkMRMLTransformNode::SafeDownCast(d->MRMLScene->GetNodeByID(newParentTransformNodeIdStr));

    // No action if the chosen transform is the same as the applied one
    vtkMRMLTransformableNode* dataNode = vtkMRMLTransformableNode::SafeDownCast(d->SubjectHierarchyNode->GetItemDataNode(shItemID));
    vtkMRMLTransformNode* currentTransformNode = (dataNode ? dataNode->GetParentTransformNode() : nullptr);
    if (currentTransformNode == newParentTransformNode)
    {
      return;
    }

    // No checks and questions when the transform is being removed
    if (!newParentTransformNode)
    {
      vtkSlicerSubjectHierarchyModuleLogic::TransformBranch(d->SubjectHierarchyNode, shItemID, nullptr, false);
      return;
    }

    // Ask the user if any child node in the branch is transformed with a transform different from the chosen one
    bool hardenExistingTransforms = false;
    if (d->SubjectHierarchyNode->IsAnyNodeInBranchTransformed(shItemID, false))
    {
      QMessageBox::StandardButton answer = QMessageBox::question(nullptr,
                                                                 tr("Some nodes in the branch are already transformed"),
                                                                 tr("Do you want to harden all already applied transforms before setting the new one?\n\n"
                                                                    "  Note: If you choose no, then the applied transform will simply be replaced."),
                                                                 QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
                                                                 QMessageBox::Yes);
      if (answer == QMessageBox::Yes)
      {
        hardenExistingTransforms = true;
      }
      else if (answer == QMessageBox::Cancel)
      {
        return;
      }
    }

    vtkSlicerSubjectHierarchyModuleLogic::TransformBranch(d->SubjectHierarchyNode, shItemID, newParentTransformNode, hardenExistingTransforms);
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::updateModelItems(vtkIdType itemID)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->MRMLScene->IsClosing())
  {
    return;
  }
  if (d->isBatchProcessing())
  {
    // The item is updated when the batch processing ends
    d->PendingItemUpdates.insert(itemID);
    return;
  }

  QModelIndexList itemIndexes = this->indexes(itemID);
  if (!itemIndexes.count())
  {
    // Can happen while the item is added, the plugin handler sets the owner plugin, which triggers
    // item modified before it can be inserted to the model
    return;
  }

  for (int currentIndex = 0; currentIndex < itemIndexes.size(); ++currentIndex)
  {
    // Note: If this loop is changed to foreach update after reparenting stops working.
    //   Apparently foreach makes a deep copy of itemIndexes, and as the indices change after the
    //   first reparenting in the updateItemFromSubjectHierarchyItem for column 0, the old indices
    //   are being used for the subsequent columns, which yield new items, and reparenting is
    //   performed on those too. With regular for and [] operator, the updated indices are got,
    //   so reparenting is only performed once, which is the desired behavior.
    QModelIndex index = itemIndexes[currentIndex];
    QStandardItem* item = this->itemFromIndex(index);
    int oldRow = item->row();
    QStandardItem* oldParent = item->parent();

    this->updateItemFromSubjectHierarchyItem(item, itemID, item->column());

    // If the item was reparented, then we need to rescan the indexes again as they may be wrong
    if (item->row() != oldRow || item->parent() != oldParent)
    {
      int oldSize = itemIndexes.size();
      itemIndexes = this->indexes(itemID);
      int newSize = itemIndexes.size();
      if (oldSize != newSize)
      {
        qCritical() << Q_FUNC_INFO << ": Index mismatch";
        return;
      }
    }
  }
}

//-----------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onEvent(vtkObject* caller, unsigned long event, void* clientData, void* callData)
{
  vtkMRMLSubjectHierarchyNode* shNode = reinterpret_cast<vtkMRMLSubjectHierarchyNode*>(caller);
  vtkMRMLScene* scene = reinterpret_cast<vtkMRMLScene*>(caller);
  qMRMLSubjectHierarchyModel* sceneModel = reinterpret_cast<qMRMLSubjectHierarchyModel*>(clientData);
  if (!sceneModel || (!shNode && !scene))
  {
    qCritical() << Q_FUNC_INFO << ": Invalid event parameters";
    return;
  }

  // Get item ID for subject hierarchy node events
  vtkIdType itemID = vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  if (callData)
  {
    vtkIdType* itemIdPtr = reinterpret_cast<vtkIdType*>(callData);
    if (itemIdPtr)
    {
      itemID = *itemIdPtr;
    }
  }

  // Get node for scene events
  vtkMRMLNode* node = reinterpret_cast<vtkMRMLNode*>(callData);

  switch (event)
  {
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemAddedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemAboutToBeRemovedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemRemovedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemModifiedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemTransformModifiedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemReparentedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemDisplayModifiedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemChildrenReorderedEvent:
      if (itemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
      {
        // Item events are compressed (and invoked without item ID) if they are invoked while the subject hierarchy
        // node is being modified (between StartModify and EndModify)
        sceneModel->d_func()->onItemEventWithoutItemID();
        return;
      }
      break;
    default: break;
  }

  switch (event)
  {
    case vtkCommand::ModifiedEvent: sceneModel->onSubjectHierarchyNodeModified(); break;
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemAddedEvent: sceneModel->onSubjectHierarchyItemAdded(itemID); break;
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemAboutToBeRemovedEvent: sceneModel->onSubjectHierarchyItemAboutToBeRemoved(itemID); break;
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemRemovedEvent: sceneModel->onSubjectHierarchyItemRemoved(itemID); break;
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemModifiedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemTransformModifiedEvent:
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemReparentedEvent: sceneModel->onSubjectHierarchyItemModified(itemID); break;
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemDisplayModifiedEvent: sceneModel->onSubjectHierarchyItemDisplayModified(itemID); break;
    case vtkMRMLSubjectHierarchyNode::SubjectHierarchyItemChildrenReorderedEvent: sceneModel->onSubjectHierarchyItemChildrenReordered(itemID); break;
    case vtkMRMLScene::EndImportEvent: sceneModel->onMRMLSceneImported(scene); break;
    case vtkMRMLScene::EndCloseEvent: sceneModel->onMRMLSceneClosed(scene); break;
    case vtkMRMLScene::StartBatchProcessEvent: sceneModel->onMRMLSceneStartBatchProcess(scene); break;
    case vtkMRMLScene::EndBatchProcessEvent: sceneModel->onMRMLSceneEndBatchProcess(scene); break;
    case vtkMRMLScene::NodeRemovedEvent: sceneModel->onMRMLNodeRemoved(node); break;
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyNodeModified()
{
  Q_D(qMRMLSubjectHierarchyModel);
  // The subject hierarchy node invokes ModifiedEvent after each item event, so changes that are reported
  // by item events must not trigger a rebuild (that would make almost every batch processing end with a rebuild
  // instead of updating only the modified items).
  // The only change that is not reported by item events is replacing the content of the node when a scene view
  // is restored (see vtkMRMLSubjectHierarchyNode::Copy). Restoring is always done in batch processing state,
  // so the model is rebuilt when the batch processing ends.
  if (d->MRMLScene && d->MRMLScene->IsRestoring() && !d->MRMLScene->IsClosing() && d->isBatchProcessing())
  {
    d->RebuildPending = true;
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyItemAdded(vtkIdType itemID)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->isBatchProcessing())
  {
    // Many items may be added while the scene is batch processing (e.g. when a scene is imported).
    // Instead of inserting the items one by one, the whole model is rebuilt when the batch processing ends.
    // The item is inserted earlier if it is looked up (see indexFromSubjectHierarchyItem).
    d->RebuildPending = true;
    d->ItemsAddedInBatch.insert(itemID);
    return;
  }
  this->insertSubjectHierarchyItem(itemID);
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyItemAboutToBeRemoved(vtkIdType itemID)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->MRMLScene->IsClosing() || d->isBatchProcessing())
  {
    d->RebuildPending = true;
    d->ItemsAddedInBatch.erase(itemID);
    // The item is not removed from the model until it is rebuilt, but it must not be found anymore
    d->RowCache.remove(itemID);
    return;
  }

  // The item is looked up in the cache directly (and not using indexFromSubjectHierarchyItem)
  // to prevent inserting the item that is about to be removed
  d->ItemsAddedInBatch.erase(itemID);
  QStandardItem* item = d->RowCache.value(itemID, nullptr);
  QModelIndex itemIndex = (item ? item->index() : QModelIndex());
  if (itemIndex.isValid())
  {
    // The children may be lost if not reparented, we ensure they got reparented.
    while (item->rowCount())
    {
      // Need to remove the children from the removed item because they would be automatically deleted in QStandardItemModel::removeRow()
      d->Orphans.push_back(item->takeRow(0));
    }
    // Remove the item from any orphan list if it exist as we don't want to add it back later in onSubjectHierarchyItemRemoved
    for (QList<QStandardItem*> orphans : d->Orphans)
    {
      if (orphans.contains(item))
      {
        d->Orphans.removeAll(orphans);
      }
    }
    this->removeRow(itemIndex.row(), itemIndex.parent());
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyItemRemoved(vtkIdType removedItemID)
{
  Q_D(qMRMLSubjectHierarchyModel);
  Q_UNUSED(removedItemID);
  if (d->MRMLScene->IsClosing() || d->isBatchProcessing())
  {
    d->RebuildPending = true;
    return;
  }
  // The removed item may have had children, if they haven't been updated, they are likely to be lost
  // (not reachable when browsing the model), we need to reparent them.
  for (QList<QStandardItem*> orphans : d->Orphans)
  {
    QStandardItem* orphan = orphans[0];
    // Make sure that the orphans have not already been reparented.
    if (orphan->parent())
    {
      continue;
    }
    vtkIdType itemID = this->subjectHierarchyItemFromItem(orphan);
    int newIndex = this->subjectHierarchyItemIndex(itemID);
    QStandardItem* newParentItem = this->itemFromSubjectHierarchyItem(this->parentSubjectHierarchyItem(itemID));
    if (!newParentItem)
    {
      newParentItem = this->subjectHierarchySceneItem();
    }
    // Reparent orphans
    if (!newParentItem)
    {
      // it can happen if the scene is not set yet
      continue;
    }
    newParentItem->insertRow(newIndex, orphans);
  }
  d->Orphans.clear();
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyItemModified(vtkIdType itemID)
{
  Q_D(qMRMLSubjectHierarchyModel);

  if (d->isBatchProcessing())
  {
    // The model items are updated when the batch processing ends. The item is not looked up here,
    // because that would insert items that were added during the batch processing one by one.
    this->updateModelItems(itemID);
    return;
  }

  // Snapshot both the item's own visibility and its parent-hidden state before
  // the update so we can detect either kind of change afterwards.
  // - VisibilityRole changes when the item's own display node is toggled
  //   (folder items fire SubjectHierarchyItemModifiedEvent for this, not DisplayModifiedEvent).
  // - ParentVisibilityRole changes when the item is reparented into/out of a
  //   hidden subtree via drag-and-drop (SubjectHierarchyItemReparentedEvent).
  // In both cases we need to cascade the update to all descendants.
  int previousVisible = -1;
  bool previousParentVisible = true;
  if (this->visibilityColumn() >= 0)
  {
    QStandardItem* visItem = this->itemFromSubjectHierarchyItem(itemID, this->visibilityColumn());
    if (visItem)
    {
      if (!visItem->data(VisibilityRole).isNull())
      {
        previousVisible = visItem->data(VisibilityRole).toInt();
      }
      if (!visItem->data(ParentVisibilityRole).isNull())
      {
        previousParentVisible = visItem->data(ParentVisibilityRole).toBool();
      }
    }
  }

  this->updateModelItems(itemID);

  // Cascade to descendants whenever own visibility or effective parent visibility changed.
  if (this->visibilityColumn() >= 0 && d->SubjectHierarchyNode)
  {
    QStandardItem* visItem = this->itemFromSubjectHierarchyItem(itemID, this->visibilityColumn());
    int currentVisible = visItem ? visItem->data(VisibilityRole).toInt() : -1;
    bool currentParentVisible = visItem ? visItem->data(ParentVisibilityRole).toBool() : true;
    if (currentVisible != previousVisible || currentParentVisible != previousParentVisible)
    {
      std::vector<vtkIdType> childrenIDs;
      d->SubjectHierarchyNode->GetItemChildren(itemID, childrenIDs, /*recursive=*/true);
      for (vtkIdType childID : childrenIDs)
      {
        this->updateModelItems(childID);
      }
    }
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyItemDisplayModified(vtkIdType itemID)
{
  Q_D(qMRMLSubjectHierarchyModel);
  this->updateModelItems(itemID);
  // Also update all descendants: their visibility icons may need to be grayed out or restored
  // depending on whether this item's visibility was turned on or off.
  if (d->SubjectHierarchyNode)
  {
    std::vector<vtkIdType> childrenIDs;
    d->SubjectHierarchyNode->GetItemChildren(itemID, childrenIDs, /*recursive=*/true);
    for (vtkIdType childID : childrenIDs)
    {
      this->updateModelItems(childID);
    }
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onSubjectHierarchyItemChildrenReordered(vtkIdType parentItemID)
{
  // reorder child items of itemID to match order of child items in the SH node

  Q_D(qMRMLSubjectHierarchyModel);
  if (d->MRMLScene->IsClosing() || d->isBatchProcessing())
  {
    d->RebuildPending = true;
    return;
  }

  QStandardItem* newParentItem = this->itemFromSubjectHierarchyItem(parentItemID);
  if (!newParentItem)
  {
    qWarning() << Q_FUNC_INFO << ": parent item not found by ID" << parentItemID;
    return;
  }

  std::vector<vtkIdType> childrenItemIDs;
  d->SubjectHierarchyNode->GetItemChildren(parentItemID, childrenItemIDs);
  QHash<vtkIdType, int> positionsInShNode;
  for (int positionInShNode = 0; positionInShNode < static_cast<int>(childrenItemIDs.size()); ++positionInShNode)
  {
    vtkIdType childItemID = childrenItemIDs[positionInShNode];
    positionsInShNode[childItemID] = positionInShNode;

    QStandardItem* childItem = this->itemFromSubjectHierarchyItem(childItemID);
    if (!childItem)
    {
      qWarning() << Q_FUNC_INFO << ": child item not found by ID" << childItemID;
      continue;
    }
    QStandardItem* formerParentItem = childItem->parent();
    if (!formerParentItem)
    {
      qWarning() << Q_FUNC_INFO << ": parent not found of item ID" << childItemID;
      continue;
    }

    if (newParentItem != formerParentItem)
    {
      // Reparent item in model
      QList<QStandardItem*> children = formerParentItem->takeRow(childItem->row());
      newParentItem->insertRow(qMin(positionInShNode, newParentItem->rowCount()), children);
    }
  }

  // Reorder the child items with a single sort operation. Moving rows one by one would make proxy models and views
  // process each move separately, which can take seconds when there are many items (e.g., when importing a scene).
  // Rows that do not correspond to a child item in the subject hierarchy (such as the "None" item) are kept on top.

  // Compute the sorting key of each child row: its position in the subject hierarchy node,
  // or a negative value (preserving the current order) for rows that are not in the subject hierarchy.
  // Sorting is skipped if the rows are already in the requested order.
  const int rowCount = newParentItem->rowCount();
  QList<QPair<QStandardItem*, int>> childOrders;
  bool reorderNeeded = false;
  for (int row = 0; row < rowCount; ++row)
  {
    QStandardItem* childItem = newParentItem->child(row);
    if (!childItem)
    {
      continue;
    }
    int childOrder = row - rowCount;
    QVariant childItemID = childItem->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole);
    if (childItemID.isValid())
    {
      QHash<vtkIdType, int>::const_iterator positionIt = positionsInShNode.constFind(childItemID.toLongLong());
      if (positionIt != positionsInShNode.constEnd())
      {
        childOrder = positionIt.value();
      }
    }
    if (!childOrders.isEmpty() && childOrder < childOrders.last().second)
    {
      reorderNeeded = true;
    }
    childOrders << qMakePair(childItem, childOrder);
  }
  if (!reorderNeeded)
  {
    return;
  }
  // Set up temporary sorting: store the sorting keys in the ChildOrderRole of the child items
  // and make the model sort by this role. Signals are blocked, as the sorting keys are only used
  // internally and views do not need to be notified about these temporary changes.
  const int previousSortRole = this->sortRole();
  {
    const QSignalBlocker blocker(this);
    for (const QPair<QStandardItem*, int>& childOrder : childOrders)
    {
      childOrder.first->setData(childOrder.second, qMRMLSubjectHierarchyModel::ChildOrderRole);
    }
    this->setSortRole(qMRMLSubjectHierarchyModel::ChildOrderRole);
  }

  // Sort the child rows. This emits a single layout change, which proxy models and views can process
  // efficiently, and it keeps persistent model indexes (such as the selection in views) valid.
  // Only the direct children have sorting keys set, and the sort is stable, therefore
  // the order of grandchildren does not change (even though sortChildren is recursive).
  newParentItem->sortChildren(0);

  // Restore the previous sorting settings and remove the temporary sorting keys (again, without notifying views).
  {
    const QSignalBlocker blocker(this);
    this->setSortRole(previousSortRole);
    for (const QPair<QStandardItem*, int>& childOrder : childOrders)
    {
      childOrder.first->setData(QVariant(), qMRMLSubjectHierarchyModel::ChildOrderRole);
    }
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onMRMLSceneImported(vtkMRMLScene* scene)
{
  Q_UNUSED(scene);
  Q_D(qMRMLSubjectHierarchyModel);
  // The model is rebuilt here (and not only when the batch processing ends, which always follows the end of
  // the import) so that other observers of the scene import can already use the updated model.
  d->validateAfterBatchProcessing();
  if (d->RebuildPending)
  {
    this->rebuildFromSubjectHierarchy();
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onMRMLSceneClosed(vtkMRMLScene* scene)
{
  // Make sure there is one subject hierarchy node in the scene, and it is used by the model
  vtkMRMLSubjectHierarchyNode* newSubjectHierarchyNode = vtkMRMLSubjectHierarchyNode::ResolveSubjectHierarchy(scene);
  if (!newSubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": No subject hierarchy node could be retrieved from the scene";
  }

  this->setSubjectHierarchyNode(newSubjectHierarchyNode);
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onMRMLSceneStartBatchProcess(vtkMRMLScene* scene)
{
  Q_UNUSED(scene);
  Q_D(qMRMLSubjectHierarchyModel);
  d->BatchProcessing = true;
  emit subjectHierarchyAboutToBeUpdated();
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onMRMLSceneEndBatchProcess(vtkMRMLScene* scene)
{
  Q_UNUSED(scene);
  Q_D(qMRMLSubjectHierarchyModel);
  d->BatchProcessing = false;
  // Only rebuild if the structure of the subject hierarchy was changed during the batch processing
  // (the changes were not applied to the model one by one)
  d->validateAfterBatchProcessing();
  if (d->RebuildPending)
  {
    this->rebuildFromSubjectHierarchy();
    return;
  }
  // Update the items that were modified during the batch processing.
  // The model is not rebuilt (that would reset the scroll position, selection, and cell widgets in the views).
  std::set<vtkIdType> pendingItemUpdates;
  pendingItemUpdates.swap(d->PendingItemUpdates);
  for (const vtkIdType itemID : pendingItemUpdates)
  {
    this->onSubjectHierarchyItemModified(itemID);
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onMRMLNodeRemoved(vtkMRMLNode* node)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->MRMLScene->IsClosing())
  {
    return;
  }

  if (node->IsA("vtkMRMLSubjectHierarchyNode"))
  {
    // Make sure there is one subject hierarchy node in the scene, and it is used by the model
    vtkMRMLSubjectHierarchyNode* newSubjectHierarchyNode = vtkMRMLSubjectHierarchyNode::ResolveSubjectHierarchy(d->MRMLScene);
    if (!newSubjectHierarchyNode)
    {
      qCritical() << Q_FUNC_INFO << ": No subject hierarchy node could be retrieved from the scene";
    }

    this->setSubjectHierarchyNode(newSubjectHierarchyNode);
  }
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onItemChanged(QStandardItem* item)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->PendingItemModified >= 0)
  {
    ++d->PendingItemModified;
    return;
  }
  // When a drag&drop occurs, the order of the items called with onItemChanged is
  // random, it could be the item in column 1 then the item in column 0
  if (!d->DraggedSubjectHierarchyItems.empty())
  {
    // Item changed will be triggered multiple times in course of the drag&drop event. Setting this flag
    // makes sure the final onItemChanged with the collected DraggedSubjectHierarchyItems is called only once.
    if (!d->DelayedItemChangedInvoked)
    {
      d->DelayedItemChangedInvoked = true;
      QTimer::singleShot(50, this, SLOT(delayedItemChanged()));
    }
    return;
  }

  this->updateSubjectHierarchyItemFromItem(this->subjectHierarchyItemFromItem(item), item);
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::delayedItemChanged()
{
  Q_D(qMRMLSubjectHierarchyModel);

  if (!d->SubjectHierarchyNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy";
    return;
  }

  // Update order of items in the subject hierarchy node from the current order in the model.
  // First collect all information about the drag-and-drops (so that later we can undo the failed ones),
  // then update the subject hierarchy node with the new order,
  // finally let plugins finalize or request revert of the drag-and-drop.

  // List to preserve order of drag-and-drops (QMap does not preserve order)
  QList<vtkIdType> draggedShItemIds;
  QMap<vtkIdType, qMRMLSubjectHierarchyModelPrivate::ItemDragInfo> itemsDragInfo;

  // Get parents of all dragged items
  std::vector<QStandardItem*> draggedParentShItems;
  for (const vtkIdType& draggedShItemID : d->DraggedSubjectHierarchyItems)
  {
    QStandardItem* draggedShItem = this->itemFromSubjectHierarchyItem(draggedShItemID);
    if (!draggedShItem)
    {
      continue;
    }
    QStandardItem* draggedParentShItem = draggedShItem->parent();
    if (!draggedParentShItem)
    {
      continue;
    }

    // Don't do the following if the row is not complete (reparenting an incomplete row might lead to errors;
    // if there is no child yet for a given column, it will get there next time updateNodeFromItem is called).
    // updateNodeFromItem is called for every item drag&dropped (we ensure that all the indexes of the row are
    // reparented when entering the d&d function)
    bool incompleteItem = false;
    int columnCount = draggedParentShItem->columnCount();
    for (int col = 0; col < columnCount; ++col)
    {
      if (draggedParentShItem->child(draggedShItem->row(), col) == nullptr)
      {
        incompleteItem = true;
        break;
      }
    }
    if (incompleteItem)
    {
      continue;
    }

    vtkIdType oldParentShItemID = this->parentSubjectHierarchyItem(draggedShItemID);
    vtkIdType newParentShItemID = this->subjectHierarchyItemFromItem(draggedParentShItem);

    qMRMLSubjectHierarchyModelPrivate::ItemDragInfo dragInfo;
    dragInfo.parentItemID = newParentShItemID;
    dragInfo.originalParentItemID = oldParentShItemID;
    dragInfo.originalIndexUnderParent = this->subjectHierarchyItemIndex(draggedShItemID);
    itemsDragInfo[draggedShItemID] = dragInfo;

    if (!this->canBeAParent(newParentShItemID))
    {
      itemsDragInfo[draggedShItemID].revert = true;
      continue;
    }

    // If dropped from within the subject hierarchy tree
    qSlicerSubjectHierarchyAbstractPlugin* selectedPlugin = d->pluginForReparenting(draggedShItemID, oldParentShItemID, newParentShItemID);
    if (!selectedPlugin)
    {
      itemsDragInfo[draggedShItemID].revert = true;
      continue;
    }

    itemsDragInfo[draggedShItemID].plugin = selectedPlugin;
    draggedShItemIds.push_back(draggedShItemID);

    // Notify observers before MRML update
    emit aboutToReparentByDragAndDrop(draggedShItemID, newParentShItemID);

    if (oldParentShItemID != vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
    {
      // Skip if already added
      if (std::find(draggedParentShItems.begin(), draggedParentShItems.end(), draggedParentShItem) != draggedParentShItems.end())
      {
        continue;
      }
      draggedParentShItems.push_back(draggedParentShItem);
    }
  }

  // Revert invalid or unneeded drag-and-drops now to minimize unnecessary item reorderings
  d->completePendingDragAndDropReverts(itemsDragInfo);

  // Notify plugin about reparenting
  for (vtkIdType draggedShItemID : draggedShItemIds)
  {
    vtkIdType newParentShItemID = itemsDragInfo[draggedShItemID].parentItemID;
    qSlicerSubjectHierarchyAbstractPlugin* selectedPlugin = itemsDragInfo[draggedShItemID].plugin;

    // Have the selected plugin reparent the node
    bool successfullyReparentedByPlugin = selectedPlugin && selectedPlugin->reparentItemInsideSubjectHierarchy(draggedShItemID, newParentShItemID);
    if (!successfullyReparentedByPlugin)
    {
      // The plugin requested revert of the drag-and-drop. This is not necessarily an error, for example drag-and-drop may trigger an import operation that
      // leaves the original node in place.
      itemsDragInfo[draggedShItemID].revert = true;
      continue;
    }

    // Notify observers after MRML update
    emit reparentedByDragAndDrop(draggedShItemID, newParentShItemID);
  }

  // Revert failed drag-and-drops
  d->completePendingDragAndDropReverts(itemsDragInfo);

  // Update children order in the subject hierarchy node for each parent
  // All children items of a parent item are reordered at once, because if we only
  // move a single item then the first change triggers an update of the model from the
  // subject hierarchy node, overwriting the order in the model.
  for (QStandardItem* draggedParentShItem : draggedParentShItems)
  {
    vtkIdType parentItemID = this->subjectHierarchyItemFromItem(draggedParentShItem);
    vtkNew<vtkIdList> childIDs;
    // Get all children of the dragged parent item
    for (int row = 0; row < draggedParentShItem->rowCount(); ++row)
    {
      QStandardItem* childItem = draggedParentShItem->child(row);
      if (!childItem)
      {
        continue;
      }
      vtkIdType childItemID = this->subjectHierarchyItemFromItem(childItem);
      if (childItemID != vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
      {
        childIDs->InsertNextId(childItemID);
      }
    }
    // Reorder item children in the subject hierarchy node
    d->SubjectHierarchyNode->ReorderItemChildren(parentItemID, childIDs);
  }

  // Re-select dropped items.
  // Only needed if drag-and-dropping inside the widget (reparenting removes selection).
  if (d->IsDroppedInside)
  {
    emit requestSelectItems(d->DraggedSubjectHierarchyItems);
  }
  // Reset state
  d->DraggedSubjectHierarchyItems.clear();
  d->DelayedItemChangedInvoked = false;
  d->IsDroppedInside = false;
}

//------------------------------------------------------------------------------
Qt::DropActions qMRMLSubjectHierarchyModel::supportedDropActions() const
{
  return Qt::MoveAction;
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::nameColumn() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->NameColumn;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setNameColumn(int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->NameColumn = column;
  this->updateColumnCount();
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::idColumn() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->IDColumn;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setIDColumn(int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->IDColumn = column;
  this->updateColumnCount();
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::visibilityColumn() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->VisibilityColumn;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setVisibilityColumn(int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->VisibilityColumn = column;
  this->updateColumnCount();
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::colorColumn() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->ColorColumn;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setColorColumn(int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->ColorColumn = column;
  this->updateColumnCount();
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::transformColumn() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->TransformColumn;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setTransformColumn(int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->TransformColumn = column;
  this->updateColumnCount();
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::descriptionColumn() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->DescriptionColumn;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setDescriptionColumn(int column)
{
  Q_D(qMRMLSubjectHierarchyModel);
  d->DescriptionColumn = column;
  this->updateColumnCount();
}

//--------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setNoneEnabled(bool enable)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->NoneEnabled == enable)
  {
    return;
  }
  d->NoneEnabled = enable;
  this->rebuildFromSubjectHierarchy();
}

//--------------------------------------------------------------------------
bool qMRMLSubjectHierarchyModel::noneEnabled() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->NoneEnabled;
}

//--------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::setNoneDisplay(const QString& displayName)
{
  Q_D(qMRMLSubjectHierarchyModel);
  if (d->NoneDisplay == displayName)
  {
    return;
  }
  d->NoneDisplay = displayName;

  if (!d->NoneEnabled)
  {
    return;
  }
  const QStandardItem* sceneItem = this->subjectHierarchySceneItem();
  if (!sceneItem)
  {
    // scene is not set yet
    return;
  }
  sceneItem->child(0, this->nameColumn())->setText(d->NoneDisplay);
}

//--------------------------------------------------------------------------
QString qMRMLSubjectHierarchyModel::noneDisplay() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  return d->NoneDisplay;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::updateColumnCount()
{
  Q_D(const qMRMLSubjectHierarchyModel);

  int max = this->maxColumnId();
  int oldColumnCount = this->columnCount();
  this->setColumnCount(max + 1);
  if (oldColumnCount == 0)
  {
    this->rebuildFromSubjectHierarchy();
  }
  else
  {
    // Update all items
    if (!d->SubjectHierarchyNode)
    {
      return;
    }
    std::vector<vtkIdType> allItemIDs;
    d->SubjectHierarchyNode->GetItemChildren(d->SubjectHierarchyNode->GetSceneItemID(), allItemIDs, true);
    for (std::vector<vtkIdType>::iterator itemIt = allItemIDs.begin(); itemIt != allItemIDs.end(); ++itemIt)
    {
      this->updateModelItems(*itemIt);
    }
  }
}

//------------------------------------------------------------------------------
int qMRMLSubjectHierarchyModel::maxColumnId() const
{
  Q_D(const qMRMLSubjectHierarchyModel);
  int maxId = -1;
  maxId = qMax(maxId, d->NameColumn);
  maxId = qMax(maxId, d->DescriptionColumn);
  maxId = qMax(maxId, d->IDColumn);
  maxId = qMax(maxId, d->VisibilityColumn);
  maxId = qMax(maxId, d->ColorColumn);
  maxId = qMax(maxId, d->TransformColumn);
  return maxId;
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onHardenTransformOnBranchOfCurrentItem()
{
  Q_D(const qMRMLSubjectHierarchyModel);
  QApplication::setOverrideCursor(QCursor(Qt::BusyCursor));

  vtkIdType currentItemID = qSlicerSubjectHierarchyPluginHandler::instance()->currentItem();
  if (currentItemID)
  {
    vtkSlicerSubjectHierarchyModuleLogic::HardenTransformOnBranch(d->SubjectHierarchyNode, currentItemID);
  }

  QApplication::restoreOverrideCursor();
}

//------------------------------------------------------------------------------
void qMRMLSubjectHierarchyModel::onRemoveTransformsFromBranchOfCurrentItem()
{
  Q_D(const qMRMLSubjectHierarchyModel);
  vtkIdType currentItemID = qSlicerSubjectHierarchyPluginHandler::instance()->currentItem();
  if (currentItemID)
  {
    vtkSlicerSubjectHierarchyModuleLogic::TransformBranch(d->SubjectHierarchyNode, currentItemID, nullptr, false);
  }
}

//------------------------------------------------------------------------------
void printStandardItem(QStandardItem* item, const QString& offset)
{
  if (!item)
  {
    return;
  }
  qDebug() << offset << item << item->index() << item->text() << item->data(qMRMLSubjectHierarchyModel::SubjectHierarchyItemIDRole).toString() << item->row() << item->column()
           << item->rowCount() << item->columnCount();
  for (int i = 0; i < item->rowCount(); ++i)
  {
    for (int j = 0; j < item->columnCount(); ++j)
    {
      printStandardItem(item->child(i, j), offset + "   ");
    }
  }
}
