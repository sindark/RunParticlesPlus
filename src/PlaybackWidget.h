/*
 *  PlaybackWidget.h
 *  RunParticles
 *
 *  Created by Doug Letterman on 3/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#ifndef PLAYBACKWIDGET_H
#define PLAYBACKWIDGET_H

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSlider;

class PlaybackWidget : public QWidget
{
    Q_OBJECT

public:
    PlaybackWidget(QWidget *parent = 0);

    ~PlaybackWidget();

    void setTimeSliderMaximum(int maxSeconds);

    QString stepPlaybackRate(int delta);

public slots:
    void setTime(double mapSeconds);

    void updateStatus(const QString &msg, float pctDone);

    void hideProgress();

signals:
    void signalForward();

    void signalBack();

    void signalPause();

    void signalRewind();

    void signalTimeSliderChanged(int seconds);

    void signalPlaybackRateChanged(double newRate);

protected slots:
    void slotPlaybackRateChanged(int index);

protected:
    QLineEdit *_currentTimeLineEdit;

    QPushButton *_playButton;

    QPushButton *_reverseButton;

    QPushButton *_pauseButton;

    QPushButton *_rewindButton;

    QSlider *_slider;

    QComboBox *_playSpeedCombo;

    QProgressBar *_progressBar;

    QLabel *_statusLabel;
};

#endif
