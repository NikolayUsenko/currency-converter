#ifndef APPLOG_H
#define APPLOG_H

#include <QString>

namespace AppLog {
// Вызывать после установки имени приложения и до создания рабочих потоков.
// При ошибке штатный обработчик Qt продолжает выводить сообщения.
bool install(QString *error = nullptr);
QString path();
}
#endif
