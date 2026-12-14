#include "historydialog.h"

#include <QDebug>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSet>
#include <QSqlError>
#include <QSqlTableModel>
#include <QTableView>
#include <QVBoxLayout>
#include <algorithm>

HistoryDialog::HistoryDialog(const QSqlDatabase &db, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Журнал конвертаций"));
    setMinimumSize(MIN_WIDTH, MIN_HEIGHT);

    // Модель с родителем this: удалится вместе с диалогом
    m_model = new QSqlTableModel(this, db);
    m_model->setTable(QStringLiteral("conversions"));
    m_model->setEditStrategy(QSqlTableModel::OnManualSubmit);   // правки копятся до submitAll()
    m_model->setSort(0, Qt::DescendingOrder);                   // новые записи сверху
    m_model->setHeaderData(1, Qt::Horizontal, tr("Время"));
    m_model->setHeaderData(2, Qt::Horizontal, tr("Из"));
    m_model->setHeaderData(3, Qt::Horizontal, tr("В"));
    m_model->setHeaderData(4, Qt::Horizontal, tr("Сумма"));
    m_model->setHeaderData(5, Qt::Horizontal, tr("Курс"));
    m_model->setHeaderData(6, Qt::Horizontal, tr("Результат"));

    auto *layout = new QVBoxLayout(this);

    auto *filterRow = new QHBoxLayout();
    filterRow->addWidget(new QLabel(tr("Валюта:"), this));
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Код, например USD (пусто — все записи)"));
    m_filter->setMaxLength(3);
    m_filter->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[A-Za-z]{0,3}")), m_filter));
    filterRow->addWidget(m_filter, /*stretch=*/1);
    layout->addLayout(filterRow);

    m_view = new QTableView(this);
    m_view->setModel(m_model);
    m_view->hideColumn(0);                                   // служебный идентификатор
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);   // записи журнала не правятся
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setAlternatingRowColors(true);
    m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(m_view, /*stretch=*/1);

    m_info = new QLabel(this);
    layout->addWidget(m_info);

    auto *buttons = new QHBoxLayout();
    m_deleteButton = new QPushButton(tr("Удалить выбранные"), this);
    m_saveButton = new QPushButton(tr("Сохранить правки"), this);
    m_revertButton = new QPushButton(tr("Отменить правки"), this);
    auto *close = new QPushButton(tr("Закрыть"), this);
    buttons->addWidget(m_deleteButton);
    buttons->addStretch();
    buttons->addWidget(m_saveButton);
    buttons->addWidget(m_revertButton);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(m_filter, &QLineEdit::textChanged, this, &HistoryDialog::applyFilter);
    connect(m_deleteButton, &QPushButton::clicked, this, &HistoryDialog::deleteSelected);
    connect(m_saveButton, &QPushButton::clicked, this, &HistoryDialog::saveChanges);
    connect(m_revertButton, &QPushButton::clicked, this, &HistoryDialog::revertChanges);
    connect(close, &QPushButton::clicked, this, &HistoryDialog::reject);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &HistoryDialog::updateState);

    if (!m_model->select()) {
        QMessageBox::warning(this, tr("Журнал"),
                             tr("Не удалось прочитать журнал: %1").arg(m_model->lastError().text()));
    }
    updateState();
}

void HistoryDialog::applyFilter()
{
    if (m_model->isDirty() && !confirmDiscard()) {
        return;   // несохранённые удаления не теряем молча
    }
    const QString code = m_filter->text().trimmed().toUpper();
    // Значение подставляется в условие текстом, поэтому апострофы удваиваются;
    // валидатор и так пропускает только латинские буквы
    QString escaped = code;
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    m_model->setFilter(code.isEmpty()
                           ? QString()
                           : QStringLiteral("from_code = '%1' OR to_code = '%1'").arg(escaped));
    m_model->select();   // условие вступает в силу только после select()
    updateState();
}

void HistoryDialog::deleteSelected()
{
    // Номера строк берём из модели выделения без повторов (в строке несколько ячеек)
    QSet<int> unique;
    const QModelIndexList selected = m_view->selectionModel()->selectedRows();
    for (const QModelIndex &index : selected)
        unique.insert(index.row());

    // Удаляем снизу вверх: номера оставшихся строк не сдвигаются
    QList<int> rows = unique.values();
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows)
        m_model->removeRow(row);   // при ручной стратегии это пометка, запись в базу — в submitAll()
    qDebug() << "[JOURNAL] помечено к удалению:" << rows.size();
    updateState();
}

void HistoryDialog::saveChanges()
{
    if (!m_model->submitAll()) {
        QMessageBox::warning(this, tr("Журнал"),
                             tr("Не удалось сохранить правки: %1").arg(m_model->lastError().text()));
        return;   // правки остаются в модели, их можно отменить или повторить
    }
    m_model->select();   // перечитать: нумерация и содержимое актуальны
    updateState();
}

void HistoryDialog::revertChanges()
{
    m_model->revertAll();
    updateState();
}

void HistoryDialog::updateState()
{
    while (m_model->canFetchMore())   // модель подгружает строки порциями
        m_model->fetchMore();
    const bool dirty = m_model->isDirty();
    m_deleteButton->setEnabled(m_view->selectionModel()->hasSelection());
    m_saveButton->setEnabled(dirty);
    m_revertButton->setEnabled(dirty);
    m_info->setText(dirty ? tr("Записей: %1. Есть несохранённые правки").arg(m_model->rowCount())
                          : tr("Записей: %1").arg(m_model->rowCount()));
}

bool HistoryDialog::confirmDiscard()
{
    const auto answer = QMessageBox::question(
        this, tr("Журнал"), tr("Есть несохранённые правки. Отменить их?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return false;
    m_model->revertAll();
    return true;
}

void HistoryDialog::reject()
{
    if (m_model->isDirty() && !confirmDiscard())
        return;
    QDialog::reject();
}
