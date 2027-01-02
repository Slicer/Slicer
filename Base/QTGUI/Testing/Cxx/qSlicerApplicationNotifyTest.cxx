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
#include <QEvent>
#include <QMessageBox>
#include <QThread>
#include <QTimer>

// Slicer includes
#include "qSlicerApplication.h"

// STD includes
#include <iostream>
#include <stdexcept>

namespace
{

//-----------------------------------------------------------------------------
// Object living in a worker thread that throws while handling a user event.
class ThrowingObject : public QObject
{
public:
  bool event(QEvent* event) override
  {
    if (event->type() == QEvent::User)
    {
      throw std::runtime_error("exception thrown from a worker thread");
    }
    return QObject::event(event);
  }
};

} // namespace

//-----------------------------------------------------------------------------
// An exception thrown while an event is delivered in a worker thread is caught
// by qSlicerApplication::notify(). The error message box must then be shown
// on the GUI thread (creating it on the worker thread crashes).
int qSlicerApplicationNotifyTest(int argc, char* argv[])
{
  qSlicerApplication app(argc, argv);
  // Show the message box instead of exiting the application
  app.setAttribute(Qt::AA_EnableTesting, false);

  QThread workerThread;
  ThrowingObject throwingObject;
  throwingObject.moveToThread(&workerThread);
  workerThread.start();

  bool messageBoxShown = false;
  bool messageBoxOnGuiThread = false;
  QTimer pollTimer;
  pollTimer.setInterval(50);
  QObject::connect(&pollTimer,
                   &QTimer::timeout,
                   [&]()
                   {
                     for (QWidget* widget : QApplication::topLevelWidgets())
                     {
                       QMessageBox* messageBox = qobject_cast<QMessageBox*>(widget);
                       if (messageBox && messageBox->isVisible())
                       {
                         messageBoxShown = true;
                         messageBoxOnGuiThread = (messageBox->thread() == app.thread());
                         messageBox->done(QMessageBox::Ok);
                         return;
                       }
                     }
                     if (messageBoxShown)
                     {
                       app.quit();
                     }
                   });
  pollTimer.start();
  // Fail instead of waiting forever if no message box is shown
  QTimer::singleShot(10000, &app, &QApplication::quit);

  QApplication::postEvent(&throwingObject, new QEvent(QEvent::User));
  app.exec();

  workerThread.quit();
  workerThread.wait();

  if (!messageBoxShown)
  {
    std::cerr << "Line " << __LINE__ << ": no error message box was shown" << std::endl;
    return EXIT_FAILURE;
  }
  if (!messageBoxOnGuiThread)
  {
    std::cerr << "Line " << __LINE__ << ": the error message box was not created on the GUI thread" << std::endl;
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
