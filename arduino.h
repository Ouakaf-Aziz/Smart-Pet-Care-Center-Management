#ifndef ARDUINO_H
#define ARDUINO_H

#include <QByteArray>
#include <QObject>
#include <QSerialPort>
#include <QString>

// ===========================================================================
// Classe ARDUINO — communication série Qt <-> Arduino (Smart Cage)
// Utilisée par :
//   ZEINEB (INPUT)  : GSmartPetCare::lireArduino()        -> UPDATE Oracle
//   LINDA  (OUTPUT) : GSmartPetCare::envoyerEtatArduino() -> SELECT Oracle
// ===========================================================================
class Arduino : public QObject
{
    Q_OBJECT

public:
    explicit Arduino(QObject *parent = nullptr);

    bool connecterArduino();                       // ouvre le port série (9600 8N1)
    void fermerArduino();
    bool estConnecte() const;

    QByteArray lireArduino();                      // lit tous les octets reçus
    bool ecrireArduino(const QByteArray &donnee);  // envoie des octets à l'Arduino
    QString erreurArduino() const;

signals:
    void donneesDisponibles();                     // émis quand l'Arduino envoie des données

private:
    QSerialPort *serial = nullptr;
};

#endif // ARDUINO_H
