#ifndef CONVERTER_H
#define CONVERTER_H

/**
 * @brief Бизнес-логика конвертации валют (без зависимости от GUI).
 *
 * Выделена в core, чтобы её можно было покрыть юнит-тестами (QTest).
 */
class Converter
{
public:
    /**
     * @brief Переводит сумму из одной валюты в другую через рубль.
     * @param amount    сумма в исходной валюте
     * @param fromRate  курс исходной валюты (руб. за 1 ед.)
     * @param toRate    курс целевой валюты (руб. за 1 ед.)
     * @param ok        false при некорректной сумме, курсе или непредставимом результате; может быть nullptr
     * @return сумма в целевой валюте или 0 при ошибке
     */
    static double convert(double amount, double fromRate, double toRate,
                          bool *ok = nullptr);
};

#endif // CONVERTER_H
