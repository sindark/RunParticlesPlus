#include "GpxHandler.h"

#include <QDateTime>
#include <QtDebug>

GpxHandler::GpxHandler(QList<Track*> *tracks) :
    _tracks(tracks),
    _trkSegCount(0),
    _markSegmentBreak(false),
    _track(NULL),
    _inTrk(false),
    _inTrkSeg(false),
    _inTrkPt(false),
    _inName(false),
    _inTime(false),
    _inType(false),
    _inEle(false)
{
}

bool
GpxHandler::startElement(const QString &,
                         const QString &,
                         const QString &qName,
                         const QXmlAttributes &attributes)
{
    if (qName == "trk") {
        _track = new Track();
        _inTrk = true;
        _trkSegCount = 0;
        _markSegmentBreak = false;
    } else if (qName == "trkseg" && _inTrk) {
        _inTrkSeg = true;
        if (_trkSegCount > 0)
            _markSegmentBreak = true;
        ++_trkSegCount;
    } else if (qName == "trkpt" && _inTrkSeg) {
        _inTrkPt = true;
        _point = TrackPoint();
        _point.pos.y = attributes.value("lat").toDouble();
        _point.pos.x = attributes.value("lon").toDouble();
        _point.segmentBreak = _markSegmentBreak;
        _markSegmentBreak = false;
    } else if (qName == "name" && _inTrk && !_inTrkSeg) {
        _inName = true;
        _currentText.clear();
    } else if (qName == "type" && _inTrk && !_inTrkSeg) {
        _inType = true;
        _currentText.clear();
    } else if (qName == "time" && _inTrkPt) {
        _inTime = true;
        _currentText.clear();
    } else if (qName == "ele" && _inTrkPt) {
        _inEle = true;
        _currentText.clear();
    }
    return true;
}

bool
GpxHandler::endElement(const QString &,
                       const QString &,
                       const QString &qName)
{
    if (qName == "trk") {
        if (_track && !_track->points.empty()) {
            _tracks->append(_track);
        } else {
            delete _track;
        }
        _track = NULL;
        _inTrk = false;
    } else if (qName == "trkseg") {
        _inTrkSeg = false;
    } else if (qName == "trkpt" && _inTrkPt) {
        if (_track)
            _track->points.append(_point);
        _inTrkPt = false;
    } else if (qName == "name" && _inName) {
        if (_track)
            _track->name = _currentText.trimmed();
        _inName = false;
    } else if (qName == "type" && _inType) {
        if (_track)
            _track->sport = _currentText.trimmed();
        _inType = false;
    } else if (qName == "time" && _inTime) {
        QDateTime dt = QDateTime::fromString(_currentText.trimmed(), Qt::ISODate);
        if (!dt.isValid())
            dt = QDateTime::fromString(_currentText.trimmed(), Qt::ISODateWithMs);
        _point.time = dt.toSecsSinceEpoch();
        _inTime = false;
    } else if (qName == "ele" && _inEle) {
        bool ok = false;
        double val = _currentText.trimmed().toDouble(&ok);
        if (ok) {
            _point.ele = val;
            _point.hasEle = true;
        }
        _inEle = false;
    }
    return true;
}

bool
GpxHandler::characters(const QString &str)
{
    _currentText += str;
    return true;
}

bool
GpxHandler::fatalError(const QXmlParseException &exception)
{
    _errorStr = QString("Parse error at line %1, column %2:\n%3")
        .arg(exception.lineNumber())
        .arg(exception.columnNumber())
        .arg(exception.message());
    return false;
}

QString
GpxHandler::errorString() const
{
    return _errorStr;
}
