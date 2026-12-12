#include "GpxHandler.h"

#include <QtDebug>
#include <QFile>

GpxHandler::GpxHandler() :
    _track(NULL)
{
}

bool
GpxHandler::readFile(const QString &fileName, QList<Track*> &tracks, QString &error)
{
    QFile file(fileName);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        error = QString("Cannot read file %1: %2")
            .arg(fileName)
            .arg(file.errorString());
        return false;
    }

    _xml.setDevice(&file);

    bool inTrk = false;
    bool inTrkSeg = false;
    bool inTrkPt = false;
    bool inName = false;
    bool inTime = false;
    bool inType = false;
    bool inEle = false;
    int trkSegIndex = 0;
    bool markNextSegmentBreak = false;

    double lon = 0.0, lat = 0.0;
    double ele = 0.0;
    bool hasEle = false;
    time_t time = 0;

    while (!_xml.atEnd()) {
        _xml.readNext();
        if (_xml.isStartElement()) {
            QStringView tagName = _xml.name();
            if (tagName == QStringLiteral("trk")) {
                _track = new Track();
                _track->filePath = fileName;
                inTrk = true;
                trkSegIndex = 0;
                markNextSegmentBreak = false;
            } else if (tagName == QStringLiteral("trkseg") && inTrk) {
                inTrkSeg = true;
                if (trkSegIndex > 0)
                    markNextSegmentBreak = true;
                ++trkSegIndex;
            } else if (tagName == QStringLiteral("trkpt") && inTrkSeg) {
                QXmlStreamAttributes attrs = _xml.attributes();
                lat = attrs.value("lat").toDouble();
                lon = attrs.value("lon").toDouble();
                ele = 0.0;
                hasEle = false;
                time = 0;
                inTrkPt = true;
            } else if (tagName == QStringLiteral("name") && inTrk && !inTrkSeg) {
                inName = true;
            } else if (tagName == QStringLiteral("time") && inTrkPt) {
                inTime = true;
            } else if (tagName == QStringLiteral("type") && inTrk) {
                inType = true;
            } else if (tagName == QStringLiteral("ele") && inTrkPt) {
                inEle = true;
            }
        } else if (_xml.isEndElement()) {
            QStringView tagName = _xml.name();
            if (tagName == QStringLiteral("trk")) {
                if (!_track->points.empty()) {
                    tracks.append(_track);
                } else {
                    delete _track;
                }
                _track = NULL;
                inTrk = false;
            } else if (tagName == QStringLiteral("trkseg")) {
                inTrkSeg = false;
            } else if (tagName == QStringLiteral("trkpt") && inTrkSeg) {
                TrackPoint pt = hasEle ? TrackPoint(LonLat(lon, lat), time, ele)
                                       : TrackPoint(LonLat(lon, lat), time);
                pt.segmentBreak = markNextSegmentBreak;
                markNextSegmentBreak = false;
                _track->points.append(pt);
                inTrkPt = false;
            } else if (tagName == QStringLiteral("name")) {
                inName = false;
            } else if (tagName == QStringLiteral("time")) {
                inTime = false;
            } else if (tagName == QStringLiteral("type")) {
                inType = false;
            } else if (tagName == QStringLiteral("ele")) {
                inEle = false;
            }
        } else if (_xml.isCharacters()) {
            QString text = _xml.text().toString().trimmed();
            if (text.isEmpty())
                continue;
            if (inName && _track) {
                _track->name = text;
            } else if (inType && _track) {
                _track->sport = text;
            } else if (inTime && inTrkPt) {
                QDateTime dt = QDateTime::fromString(text, Qt::ISODate);
                if (!dt.isValid())
                    dt = QDateTime::fromString(text, Qt::ISODateWithMs);
                time = dt.toSecsSinceEpoch();
            } else if (inEle && inTrkPt) {
                bool ok = false;
                double val = text.toDouble(&ok);
                if (ok) {
                    ele = val;
                    hasEle = true;
                }
            }
        }
    }

    if (_xml.hasError()) {
        error = QString("XML error in %1: %2")
            .arg(fileName)
            .arg(_xml.errorString());
        return false;
    }

    return true;
}
