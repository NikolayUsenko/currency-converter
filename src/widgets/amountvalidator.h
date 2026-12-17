#ifndef AMOUNTVALIDATOR_H
#define AMOUNTVALIDATOR_H

#include <QValidator>

class AmountValidator final : public QValidator
{
public:
    using QValidator::QValidator;
    State validate(QString &input, int &pos) const override;
    static bool parse(const QString &input, double *amount);
};
#endif
