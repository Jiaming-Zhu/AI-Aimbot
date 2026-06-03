#include "AsciiProtocol.h"

static QByteArray cmd(const QString &s)
{
    return (s + ")\r\n").toUtf8();
}

QByteArray AsciiProtocol::buildMove(int dx, int dy, int segments)
{
    if (segments <= 1)
        return cmd(QString(".move(%1,%2)").arg(dx).arg(dy));
    return cmd(QString(".move(%1,%2,%3)").arg(dx).arg(dy).arg(segments));
}

QByteArray AsciiProtocol::buildClick(int button, int count, int delayMs)
{
    if (count <= 1 && delayMs <= 0)
        return cmd(QString(".click(%1)").arg(button));
    if (delayMs <= 0)
        return cmd(QString(".click(%1,%2)").arg(button).arg(count));
    return cmd(QString(".click(%1,%2,%3)").arg(button).arg(count).arg(delayMs));
}

QByteArray AsciiProtocol::buildMouseButton(const QString &btn, int state)
{
    return cmd(QString(".%1(%2)").arg(btn).arg(state));
}

QByteArray AsciiProtocol::buildWheel(int delta)
{
    return cmd(QString(".wheel(%1)").arg(delta));
}

QByteArray AsciiProtocol::buildGetPos()
{
    return cmd(".getpos()");
}

QByteArray AsciiProtocol::buildMo(int buttons, int x, int y, int wheel, int pan, int tilt)
{
    return cmd(QString(".mo(%1,%2,%3,%4,%5,%6)")
        .arg(buttons).arg(x).arg(y).arg(wheel).arg(pan).arg(tilt));
}

QByteArray AsciiProtocol::buildVersion()
{
    return cmd(".version()");
}

QByteArray AsciiProtocol::buildInfo()
{
    return cmd(".info()");
}

QByteArray AsciiProtocol::buildBaud(int baud)
{
    return cmd(QString(".baud(%1)").arg(baud));
}

QByteArray AsciiProtocol::buildEcho(int enable)
{
    return cmd(QString(".echo(%1)").arg(enable));
}

QByteArray AsciiProtocol::buildStreamStart(const QString &stream, int mode, int periodMs)
{
    return cmd(QString(".%1(%2,%3)").arg(stream).arg(mode).arg(periodMs));
}

QByteArray AsciiProtocol::buildStreamStop(const QString &stream)
{
    return cmd(QString(".%1(0)").arg(stream));
}

QString AsciiProtocol::parseResponse(const QByteArray &raw)
{
    QString s = QString::fromUtf8(raw).trimmed();
    if (s.startsWith("km."))
        s = s.mid(3);
    if (s.endsWith(">>>"))
        s = s.left(s.length() - 3).trimmed();
    int idx = s.lastIndexOf("\n>>>");
    if (idx >= 0)
        s = s.left(idx).trimmed();
    return s.isEmpty() ? QString::fromUtf8(raw).trimmed() : s;
}
