#ifndef FADEDIALOG_H
#define FADEDIALOG_H

#include <QDialog>

/**
 * @brief Диалог с плавным появлением и исчезновением через windowOpacity (ЛР8).
 *
 * windowOpacity — стандартное свойство QWidget, работает только у окон
 * верхнего уровня (у дочерних виджетов используется QGraphicsOpacityEffect).
 * Q_OBJECT не нужен: класс только переопределяет виртуальный reject().
 */
class FadeDialog : public QDialog
{
public:
    FadeDialog(const QString &title, const QString &text, QWidget *parent = nullptr);

    void showAnimated();       // opacity 0 -> 1
    void fadeOutAndClose();    // opacity 1 -> 0, затем hide()

    // Esc и крестик тоже закрывают плавно
    void reject() override;

private:
    static constexpr int FADE_IN_MS = 400;
    static constexpr int FADE_OUT_MS = 300;
    bool m_closing = false;
};

#endif // FADEDIALOG_H
