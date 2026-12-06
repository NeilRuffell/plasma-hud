// SPDX-License-Identifier: GPL-2.0-or-later
#include "hudsearchwidget.h"

#include <QEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QRegularExpression>
#include <QSet>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace
{
QString plainLabel(QString label)
{
    QString result;
    result.reserve(label.size());
    for (qsizetype i = 0; i < label.size(); ++i) {
        if (label.at(i) == u'&') {
            if (i + 1 < label.size() && label.at(i + 1) == u'&') {
                result += u'&';
                ++i;
            }
        } else {
            result += label.at(i);
        }
    }
    return result.trimmed();
}

int rankLabel(const QString &label, const QString &query)
{
    if (label.compare(query, Qt::CaseInsensitive) == 0) {
        return 0;
    }
    if (label.startsWith(query, Qt::CaseInsensitive)) {
        return 1;
    }
    const int pos = label.indexOf(query, 0, Qt::CaseInsensitive);
    if (pos > 0 && !label.at(pos - 1).isLetterOrNumber()) {
        return 2;
    }
    return pos >= 0 ? 3 : 4;
}
}

HudSearchWidget::HudSearchWidget(QWidget *parent)
    : QWidget(parent)
    , m_edit(new QLineEdit(this))
    , m_results(new QListWidget(this))
    , m_status(new QLabel(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(5);
    m_edit->setObjectName(QStringLiteral("hudSearchInput"));
    m_edit->setPlaceholderText(tr("Search menu commands…"));
    m_edit->setClearButtonEnabled(true);
    m_results->setObjectName(QStringLiteral("hudSearchResults"));
    m_results->setSelectionMode(QAbstractItemView::SingleSelection);
    m_results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_results->setTextElideMode(Qt::ElideRight);
    m_results->setUniformItemSizes(true);
    m_results->setFocusPolicy(Qt::NoFocus);
    m_status->setObjectName(QStringLiteral("hudSearchStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_edit);
    layout->addWidget(m_results, 1);
    layout->addWidget(m_status);
    setFocusProxy(m_edit);
    m_edit->installEventFilter(this);
    m_results->installEventFilter(this);
    connect(m_edit, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(m_edit, &QLineEdit::returnPressed, this, [this] { activateRow(m_results->currentRow()); });
    connect(m_results, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        activateRow(m_results->row(item));
    });
    setAvailableSize(QSize(1024, 768));
    refresh();
}

void HudSearchWidget::setAvailableSize(const QSize &size)
{
    // Keep the search popup on a single column, even for thousands of results.
    const int width = qMax(1, qMin(520, size.width() - 24));
    const int height = qMax(1, qMin(390, size.height() - 24));
    setFixedSize(width, height);
}

void HudSearchWidget::setMenuRoot(QMenu *root)
{
    m_root = root;
    refresh();
}

void HudSearchWidget::setIndexingState(bool indexing, bool incomplete)
{
    m_indexing = indexing;
    m_incomplete = incomplete;
    refresh();
}

void HudSearchWidget::focusSearch()
{
    m_edit->setFocus(Qt::PopupFocusReason);
    m_edit->selectAll();
}

void HudSearchWidget::clearQuery()
{
    m_edit->clear();
}

QList<HudSearchWidget::Entry> HudSearchWidget::collectEntries() const
{
    QList<Entry> entries;
    QSet<QMenu *> visited;
    QSet<QAction *> seen;
    std::function<void(QMenu *, const QString &)> walk = [&](QMenu *menu, const QString &path) {
        if (!menu || visited.contains(menu)) {
            return;
        }
        visited.insert(menu);
        for (auto *action : menu->actions()) {
            if (!action->isVisible() || !action->isEnabled() || action->isSeparator()) {
                continue;
            }
            const auto label = plainLabel(action->text());
            if (action->menu()) {
                walk(action->menu(), path.isEmpty() ? label : path + QStringLiteral(" › ") + label);
            } else if (!label.isEmpty() && !seen.contains(action)) {
                seen.insert(action);
                entries.append({QPointer<QAction>(action), label, path});
            }
        }
    };
    walk(m_root.data(), QString());
    return entries;
}

void HudSearchWidget::refresh()
{
    QPointer<QAction> selected;
    const int oldRow = m_results->currentRow();
    if (oldRow >= 0 && oldRow < m_matches.size()) {
        selected = m_matches.at(oldRow).action;
    }

    const auto query = m_edit->text().simplified();
    const auto words = query.split(u' ', Qt::SkipEmptyParts);
    m_matches.clear();
    if (!query.isEmpty()) {
        for (const auto &entry : collectEntries()) {
            const auto haystack = words.size() == 1 ? entry.label : entry.label + u' ' + entry.path;
            if (std::all_of(words.cbegin(), words.cend(), [&](const QString &word) {
                    return haystack.contains(word, Qt::CaseInsensitive);
                })) {
                m_matches.append(entry);
            }
        }
        std::stable_sort(m_matches.begin(), m_matches.end(), [&](const Entry &a, const Entry &b) {
            return rankLabel(a.label, query) < rankLabel(b.label, query);
        });
    }

    m_results->setUpdatesEnabled(false);
    m_results->clear();
    int selectedRow = -1;
    for (const auto &entry : std::as_const(m_matches)) {
        const auto display = entry.path.isEmpty() ? entry.label : entry.label + QStringLiteral(" — ") + entry.path;
        auto *item = new QListWidgetItem(entry.action ? entry.action->icon() : QIcon(), display, m_results);
        item->setToolTip(display);
        if (entry.action && entry.action == selected) {
            selectedRow = m_results->count() - 1;
        }
    }
    if (m_results->count() > 0) {
        m_results->setCurrentRow(selectedRow >= 0 ? selectedRow : 0);
        m_results->scrollToItem(m_results->currentItem());
    }
    m_results->setUpdatesEnabled(true);

    QString status = query.isEmpty() ? tr("Type to search menu commands")
        : tr("%n matching command(s)", nullptr, m_matches.size());
    if (m_indexing) {
        status += QStringLiteral(" · ") + tr("Indexing…");
    } else if (m_incomplete) {
        status += QStringLiteral(" · ") + tr("Index incomplete");
    }
    m_status->setText(status);
}

void HudSearchWidget::activateRow(int row)
{
    if (row < 0 || row >= m_matches.size()) {
        return;
    }
    const QPointer<QAction> action = m_matches.at(row).action;
    // The menu may have changed since the last queued refresh.
    const auto live = collectEntries();
    if (!action || !std::any_of(live.cbegin(), live.cend(), [&](const Entry &entry) {
            return entry.action == action;
        })) {
        refresh();
        return;
    }
    Q_EMIT actionChosen();
    if (action && action->isVisible() && action->isEnabled()) {
        action->trigger();
    }
}

void HudSearchWidget::moveSelection(int offset)
{
    if (m_results->count() == 0) {
        return;
    }
    m_results->setCurrentRow(qBound(0, m_results->currentRow() + offset, m_results->count() - 1));
    m_results->scrollToItem(m_results->currentItem());
}

bool HudSearchWidget::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_edit || watched == m_results) && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        switch (key->key()) {
        case Qt::Key_Down: moveSelection(1); return true;
        case Qt::Key_Up: moveSelection(-1); return true;
        case Qt::Key_PageDown: moveSelection(qMax(1, m_results->viewport()->height() / qMax(1, m_results->sizeHintForRow(0)))); return true;
        case Qt::Key_PageUp: moveSelection(-qMax(1, m_results->viewport()->height() / qMax(1, m_results->sizeHintForRow(0)))); return true;
        case Qt::Key_Escape: Q_EMIT dismissed(); return true;
        default: break;
        }
    }
    return QWidget::eventFilter(watched, event);
}
