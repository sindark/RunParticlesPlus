/*
 *  PlaybackWidget.cpp
 *  RunParticles
 *
 *  Created by Doug Letterman on 3/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#include "PlaybackWidget.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>

#include "Util.h"

PlaybackWidget::PlaybackWidget(QWidget *parent) :
    QWidget(parent),
    _currentTimeLineEdit(new QLineEdit()),
    _playButton(new QPushButton(">")),
    _reverseButton(new QPushButton("<")),
    _pauseButton(new QPushButton("||")),
    _rewindButton(new QPushButton("|<<")),
    _slider(new QSlider(Qt::Horizontal)),
    _playSpeedCombo(new QComboBox()),
    _progressBar(new QProgressBar()),
    _statusLabel(new QLabel())
{
    setWindowTitle("Playback");

    _currentTimeLineEdit->setReadOnly(true);
    _currentTimeLineEdit->setAlignment(Qt::AlignHCenter);

    _playSpeedCombo->addItem("1x", QVariant(1.0));
    _playSpeedCombo->addItem("2x", QVariant(2.0));
    _playSpeedCombo->addItem("4x", QVariant(4.0));
    _playSpeedCombo->addItem("8x", QVariant(8.0));
    _playSpeedCombo->addItem("16x", QVariant(16.0));
    _playSpeedCombo->addItem("32x", QVariant(32.0));
    _playSpeedCombo->addItem("64x", QVariant(64.0));
    _playSpeedCombo->addItem("128x", QVariant(128.0));
    _playSpeedCombo->addItem("256x", QVariant(256.0));
    _playSpeedCombo->addItem("512x", QVariant(512.0));
    _playSpeedCombo->addItem("1024x", QVariant(1024.0));
    _playSpeedCombo->addItem("2048x", QVariant(2048.0));
    _playSpeedCombo->addItem("4096x", QVariant(4096.0));

    _progressBar->setVisible(false);
    _statusLabel->setVisible(false);

    connect(_playButton, SIGNAL(clicked()), SIGNAL(signalForward()));
    connect(_reverseButton, SIGNAL(clicked()), SIGNAL(signalBack()));
    connect(_pauseButton, SIGNAL(clicked()), SIGNAL(signalPause()));
    connect(_rewindButton, SIGNAL(clicked()), SIGNAL(signalRewind()));
    connect(_slider, SIGNAL(valueChanged(int)),
            SIGNAL(signalTimeSliderChanged(int)));
    connect(_playSpeedCombo, SIGNAL(activated(int)),
            this, SLOT(slotPlaybackRateChanged(int)));

    QVBoxLayout *myVLayout = new QVBoxLayout();
    QHBoxLayout *myHLayout = new QHBoxLayout();
    myHLayout->addWidget(_rewindButton);
    myHLayout->addWidget(_reverseButton);
    myHLayout->addWidget(_pauseButton);
    myHLayout->addWidget(_playButton);
    myHLayout->addWidget(_playSpeedCombo);
    myVLayout->addWidget(_currentTimeLineEdit);
    myVLayout->addWidget(_slider);
    myVLayout->addLayout(myHLayout);
    myVLayout->addWidget(_progressBar);
    myVLayout->addWidget(_statusLabel);
    setLayout(myVLayout);
}

PlaybackWidget::~PlaybackWidget()
{

}

void
PlaybackWidget::setTimeSliderMaximum(int maxSeconds)
{
    _slider->setMaximum(maxSeconds);
}

QString
PlaybackWidget::stepPlaybackRate(int delta)
{
    if (!_playSpeedCombo || _playSpeedCombo->count() == 0)
        return QString();

    int cur = _playSpeedCombo->currentIndex();
    int next = std::clamp(cur + delta, 0, _playSpeedCombo->count() - 1);
    if (next != cur) {
        _playSpeedCombo->setCurrentIndex(next);
        double newRate = _playSpeedCombo->itemData(next).toDouble();
        emit signalPlaybackRateChanged(newRate);
    }
    return _playSpeedCombo->currentText();
}

void
PlaybackWidget::setTime(double mapSeconds)
{
    QString time = Util::secondsToString(mapSeconds);
    _currentTimeLineEdit->setText(time);
    _slider->blockSignals(true);
    _slider->setSliderPosition(int(mapSeconds));
    _slider->blockSignals(false);
}

void
PlaybackWidget::updateStatus(const QString &msg, float pctDone)
{
    if (!_progressBar->isVisible())
        _progressBar->setVisible(true);
    if (!_statusLabel->isVisible())
        _statusLabel->setVisible(true);
    _progressBar->setValue(int(pctDone * 100.f));
    _statusLabel->setText(msg);
}

void
PlaybackWidget::hideProgress()
{
    _progressBar->setVisible(false);
    _statusLabel->setVisible(false);
}

void
PlaybackWidget::slotPlaybackRateChanged(int index)
{
    double newRate = _playSpeedCombo->itemData(index).toDouble();
    emit signalPlaybackRateChanged(newRate);
}
