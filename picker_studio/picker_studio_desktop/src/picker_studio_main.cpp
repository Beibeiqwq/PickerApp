#include <QApplication>
#include <QTimer>

#include <rclcpp/rclcpp.hpp>

#include "picker_studio/ui/main_window.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  QApplication app(argc, argv);
  app.setApplicationName("Picker 小车总控中心");
  app.setStyle("Fusion");
  app.setStyleSheet(R"(
    QMainWindow, QWidget { background: #ffffff; color: #1f2933; font-size: 13px; }
    QMenuBar, QStatusBar { background: #ffffff; border-bottom: 1px solid #d8dee5; }
    QMenuBar::item:selected { background: #e7f1f2; }
    #navigationTree { background: #ffffff; color: #34424a; border: 1px solid #d8dee5; padding: 10px 6px; }
    #navigationTree::item { min-height: 32px; padding: 2px 8px; border-radius: 5px; }
    #navigationTree::item:selected { background: #dff1f2; color: #11666b; }
    #navigationTree::item:disabled { color: #71808a; font-weight: 600; }
    QLabel#pageTitle { font-size: 22px; font-weight: 600; color: #16252c; }
    QGroupBox { background: #ffffff; border: 1px solid #d8dee5; border-radius: 6px;
      margin-top: 12px; padding-top: 12px; font-weight: 600; }
    QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }
    QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTableWidget {
      background: #ffffff; border: 1px solid #cdd5dc; border-radius: 4px; }
    QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { min-height: 30px; padding: 0 8px; }
    QTableWidget { gridline-color: #e3e8ec; alternate-background-color: #f7f9fa; }
    QHeaderView::section { background: #edf1f3; border: 0; border-right: 1px solid #d8dee5;
      border-bottom: 1px solid #d8dee5; padding: 7px; font-weight: 600; }
    QPushButton, QToolButton { background: #ffffff; border: 1px solid #b9c5cc; border-radius: 5px;
      min-height: 30px; padding: 0 10px; }
    QPushButton:hover, QToolButton:hover { background: #e7f1f2; border-color: #137c82; }
    QPushButton:disabled, QToolButton:disabled { color: #9ba8af; background: #eef1f3; }
    QPushButton[primary="true"] { background: #137c82; color: #ffffff; border-color: #137c82; }
    QLabel[status="ok"] { color: #177245; font-weight: 600; }
    QLabel[status="warning"] { color: #a55b00; font-weight: 600; }
    QTabWidget::pane { border: 1px solid #d8dee5; background: #ffffff; }
    QTabBar::tab { background: #e8edef; padding: 8px 14px; }
    QTabBar::tab:selected { background: #ffffff; color: #137c82; }
  )");
  picker_studio::MainWindow window;
  window.show();
  QTimer shutdown_timer;
  QObject::connect(&shutdown_timer, &QTimer::timeout, &app, [&app]() {
    if (!rclcpp::ok()) {
      app.quit();
    }
  });
  shutdown_timer.start(200);
  const int ret = app.exec();
  if (rclcpp::ok()) {
    rclcpp::shutdown();
  }
  return ret;
}
