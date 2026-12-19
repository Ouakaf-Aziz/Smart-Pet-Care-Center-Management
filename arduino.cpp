#include "arduino.h"

Arduino::Arduino(QObject *parent)
    : QObject(parent)
{
    serial = new QSerialPort(this);

    connect(serial, &QSerialPort::readyRead,
            this, &Arduino::donneesDisponibles);
}

bool Arduino::connecterArduino()
{
    serial->setPortName("COM5");
    serial->setBaudRate(QSerialPort::Baud9600);
    serial->setDataBits(QSerialPort::Data8);
    serial->setParity(QSerialPort::NoParity);
    serial->setStopBits(QSerialPort::OneStop);
    serial->setFlowControl(QSerialPort::NoFlowControl);

    return serial->open(QIODevice::ReadWrite);
}

void Arduino::fermerArduino()
{
    if (serial->isOpen())
        serial->close();
}

bool Arduino::estConnecte() const
{
    return serial->isOpen();
}

QByteArray Arduino::lireArduino()
{
    return serial->readAll();
}

bool Arduino::ecrireArduino(const QByteArray &donnee)
{
    if (!serial->isOpen())
        return false;

    return serial->write(donnee) == donnee.size();
}

QString Arduino::erreurArduino() const
{
    return serial->errorString();
}