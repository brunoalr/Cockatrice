/**
 * @file home_styled_button.h
 * @ingroup Widgets
 */
//! \todo Document this file.

#ifndef HOME_STYLED_BUTTON_H
#define HOME_STYLED_BUTTON_H
#include <QColor>
#include <QFont>
#include <QPair>
#include <QPixmap>
#include <QPointF>
#include <QPushButton>
#include <QSize>
#include <QString>
#include <qtmetamacros.h>
#include <tuple>

class QWidget;

class HomeStyledButton : public QPushButton
{
    Q_OBJECT
public:
    HomeStyledButton(const QString &text, QPair<QColor, QColor> gradientColors, QWidget *parent = nullptr);
    void updateStylesheet(const QPair<QColor, QColor> &colors);
    QString generateButtonStylesheet(const QPair<QColor, QColor> &colors);
public slots:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void applyInterfaceDefaultFont();

private:
    QPair<QColor, QColor> gradientColors;
    QPixmap label;
    QPointF labelPosition;
    std::tuple<QString, QFont, QSize, qreal> labelKey;
};

#endif // HOME_STYLED_BUTTON_H
