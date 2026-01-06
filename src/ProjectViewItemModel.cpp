#include "ProjectViewItemModel.h"
#include <QStandardItem>

void ProjectViewItemModel::setup(QStandardItemModel *model) {
  QStandardItem *root = model->invisibleRootItem();

  QStandardItem *setup = createNode("Setup", "qrc:/qt/qml/cfd_first_iteration/icons/setup.png");
  root->appendRow(setup);

  setup->appendRow(createNode("General", "qrc:/qt/qml/cfd_first_iteration/icons/gear.png"));
  setup->appendRow(createNode("Models", "qrc:/qt/qml/cfd_first_iteration/icons/tech.png"));
  setup->appendRow(createNode("Materials", "qrc:/qt/qml/cfd_first_iteration/icons/material.png"));
  // setup->appendRow(createNode("Cell Zone Conditions", "cube"));
  setup->appendRow(createNode("Boundary Conditions", "qrc:/qt/qml/cfd_first_iteration/icons/vectors.png"));
  // setup->appendRow(createNode("Mesh Interfaces", "grid_on"));
  // setup->appendRow(createNode("Dynamic Mesh", "refresh"));
  // setup->appendRow(createNode("Reference Values", "book"));
  //
  // // --- Solution Branch ---
  // QStandardItem* solution = createNode("Solution",
  // "check_box_outline_blank"); root->appendRow(solution);
  //
  // solution->appendRow(createNode("Methods", "settings_applications"));
  // solution->appendRow(createNode("Controls", "tune"));
  // solution->appendRow(createNode("Report Definitions", "assignment"));
  // solution->appendRow(createNode("Monitors", "desktop_windows"));
  // solution->appendRow(createNode("Cell Registers", "view_module"));
  // solution->appendRow(createNode("Initialization", "hourglass_empty"));
  // solution->appendRow(createNode("Calculation Activities", "event_note"));
  // solution->appendRow(createNode("Run Calculation", "flash_on"));
  //
  // // --- Results Branch ---
  // QStandardItem* results = createNode("Results", "pie_chart");
  // root->appendRow(results);
  //
  // QStandardItem* graphics = createNode("Graphics", "palette");
  // results->appendRow(graphics);
  // graphics->appendRow(createNode("Mesh", "grid_3x3"));
  // graphics->appendRow(createNode("Contours", "waves"));
  // graphics->appendRow(createNode("Vectors", "arrow_forward"));
  // graphics->appendRow(createNode("Pathlines", "gesture"));
  // graphics->appendRow(createNode("Particle Tracks", "scatter_plot"));
  //
  // results->appendRow(createNode("Plots", "show_chart"));
  //
  // QStandardItem* scene = createNode("Scene", "wallpaper");
  // results->appendRow(scene);
  // scene->appendRow(createNode("scene-1", "image")); // The selected item in
  // your image
  //
  // results->appendRow(createNode("Animations", "movie"));
  // results->appendRow(createNode("Reports", "article"));
}

QStandardItem *ProjectViewItemModel::createNode(const QString &text,
                                                const QString &iconPath) {
  QStandardItem *item = new QStandardItem(text);
  item->setData(iconPath, Qt::DecorationRole);

  return item;
}
