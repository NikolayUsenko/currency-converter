#ifndef HISTORYDIALOG_H
#define HISTORYDIALOG_H

#include <QDialog>
#include <QSqlDatabase>

class QCloseEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QSqlTableModel;
class QTableView;

/**
 * @brief Окно журнала конвертаций: таблица conversions на QSqlTableModel (ЛР11).
 *
 * Стратегия правок ручная: удаления накапливаются в модели и записываются
 * кнопкой «Сохранить правки» (submitAll) или отменяются кнопкой «Отменить правки»
 * (revertAll). Диалог модальный и живёт на стеке вызывающего кода, поэтому модель
 * уничтожается раньше, чем закроется соединение с базой.
 */
class HistoryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HistoryDialog(const QSqlDatabase &db, QWidget *parent = nullptr);

    void reject() override;   // Esc и крестик тоже проверяют несохранённые правки

private slots:
    void applyFilter();
    void deleteSelected();
    void saveChanges();
    void revertChanges();
    void updateState();

private:
    bool confirmDiscard();   // true — можно закрывать

    static constexpr int MIN_WIDTH = 620;
    static constexpr int MIN_HEIGHT = 380;

    QSqlTableModel *m_model = nullptr;
    QTableView *m_view = nullptr;
    QLineEdit *m_filter = nullptr;
    QLabel *m_info = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_saveButton = nullptr;
    QPushButton *m_revertButton = nullptr;
};

#endif // HISTORYDIALOG_H
