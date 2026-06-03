#ifndef VIDEOSLIDER_H
#define VIDEOSLIDER_H

#include <QSlider>

/**
 * @brief 自定义滑块，支持点击跳转
 *
 * 在 QSlider 的基础上增加 mousePressEvent 处理，实现点击任意位置滑块跳转。
 * 并发出 clicked 信号供外部连接。
 */
class VideoSlider : public QSlider {
    Q_OBJECT
public:
    explicit VideoSlider(QWidget *parent = nullptr);

signals:
    void clicked(VideoSlider *slider);   // 点击信号，携带自身指针

private:
    void mousePressEvent(QMouseEvent *ev) override;
};

#endif // VIDEOSLIDER_H
