// SPDX-License-Identifier: GPL-2.0-or-later
#include "hudsearchwidget.h"
#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QScrollBar>
#include <QDebug>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QMenu root;
    auto *branch = root.addMenu(QStringLiteral("&Filters"));
    int activated = 0;
    auto *exact = branch->addAction(QStringLiteral("&Glow"));
    QObject::connect(exact, &QAction::triggered, [&] { ++activated; });
    for (int i = 0; i < 600; ++i) {
        branch->addAction(QStringLiteral("Gradient %1").arg(i));
    }
    auto *disabled = branch->addAction(QStringLiteral("Gradient disabled"));
    disabled->setEnabled(false);
    auto *hidden = branch->addAction(QStringLiteral("Gradient hidden"));
    hidden->setVisible(false);

    HudSearchWidget widget;
    widget.setAvailableSize(QSize(800, 600));
    widget.setMenuRoot(&root);
    widget.show();
    auto *input = widget.findChild<QLineEdit *>(QStringLiteral("hudSearchInput"));
    auto *results = widget.findChild<QListWidget *>(QStringLiteral("hudSearchResults"));
    if (!input || !results) {
        return 1;
    }
    input->setText(QStringLiteral("g"));
    app.processEvents();
    if (results->count() != 601 || widget.width() > 800 || widget.height() > 600
        || results->verticalScrollBar()->maximum() <= 0) {
        qCritical() << "Broad search must remain bounded and scrollable" << results->count() << widget.size();
        return 1;
    }
    input->setText(QStringLiteral("glow"));
    if (results->count() != 1 || !results->item(0)->text().contains(QStringLiteral("Filters"))) {
        return 2;
    }
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(input, &enter);
    if (activated != 1) {
        return 3;
    }
    branch->removeAction(exact);
    widget.setMenuRoot(&root);
    if (results->count() != 0) {
        return 4;
    }
    widget.setMenuRoot(nullptr);
    input->setText(QStringLiteral("g"));
    if (results->count() != 0) {
        return 5;
    }
    qInfo() << "Bounded broad search, filtering, navigation target and activation passed";
    return 0;
}
