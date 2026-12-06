// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAction>
#include <QPointer>
#include <QWidget>

class QMenu;
class QLineEdit;
class QListWidget;
class QLabel;

class HudSearchWidget : public QWidget
{
    Q_OBJECT
public:
    explicit HudSearchWidget(QWidget *parent = nullptr);
    void setMenuRoot(QMenu *root);
    void setIndexingState(bool indexing, bool incomplete);
    void setAvailableSize(const QSize &size);
    void focusSearch();
    void clearQuery();

Q_SIGNALS:
    void actionChosen();
    void dismissed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Entry {
        QPointer<QAction> action;
        QString label;
        QString path;
    };
    QList<Entry> collectEntries() const;
    void refresh();
    void activateRow(int row);
    void moveSelection(int offset);

    QPointer<QMenu> m_root;
    QLineEdit *m_edit;
    QListWidget *m_results;
    QLabel *m_status;
    QList<Entry> m_matches;
    bool m_indexing = false;
    bool m_incomplete = false;
};
