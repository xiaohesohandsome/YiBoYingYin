#include "videoslider.h"
#include <QMouseEvent>
#include <QStyle>

/**
 * @brief 构造函数
 */
VideoSlider::VideoSlider(QWidget *parent) : QSlider(parent) {
}

/**
 * @brief 鼠标按下事件重写
 * @param ev 鼠标事件
 *
 * 根据点击位置计算滑块的值并设置，同时发出 clicked 信号。
 */
void VideoSlider::mousePressEvent(QMouseEvent *ev) {
    // 根据点击位置的x坐标计算对应的值
    int value = QStyle::sliderValueFromPosition(minimum(), maximum(),
                                                ev->pos().x(), width());
    setValue(value);

    QSlider::mousePressEvent(ev);

    // 发出自定义信号
    emit clicked(this);
}
