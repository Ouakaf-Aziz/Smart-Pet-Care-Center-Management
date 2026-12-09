#ifndef ARDUINO_H
#define ARDUINO_H

#include <QObject>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QDebug>
#include <QPointer>
#include <QMessageBox>

class QMainWindow;

// Classe Arduino : communication serie + scenario du controle d'acces RFID.
//   Arduino -> Qt : "ID:12\n"   (l'ID de l'employe lu dans la carte)
//   Qt -> Arduino : "1" = employe trouve et actif   "0" = refuse
// Tout le scenario (lecture, requete SQL, affichage) est dans Arduino::update_label().
// La classe ne connait pas GSmartPetCare : elle recoit seulement une QMainWindow generique.
class Arduino : public QObject
{
    Q_OBJECT
public:     // méthodes de la classe Arduino
    explicit Arduino(QObject *parent = nullptr);
    int connect_arduino();                   // permet de connecter le PC à Arduino
    int close_arduino();                     // permet de fermer la connexion
    void write_to_arduino(QByteArray);       // envoyer des données vers arduino
    QByteArray read_from_arduino();          // recevoir des données de la carte Arduino
    QSerialPort* getserial();                // accesseur
    QString getarduino_port_name();
    void setFenetre(QMainWindow *fenetre);   // fenetre ou afficher les resultats (barre d'etat + boite)

public slots:
    void update_label();                     // lance a chaque reception de donnees (readyRead)

private:
    // affiche le resultat : barre d'etat + boite de message non bloquante
    void afficher(QMessageBox::Icon icone, const QString &statut,
                  const QString &titre, const QString &texte);

    QSerialPort * serial;                    // voie série pour Arduino
    // Uno d'origine (vendor 0x2341 = 9025, product 0x0043 = 67 ou 0x0243)
    static const quint16 arduino_uno_vendor_id=9025;
    static const quint16 arduino_uno_producy_id=67;
    static const quint16 arduino_uno_producy_id2=0x0243;
    // Clone avec puce USB CH340 (vendor 0x1A86, product 0x7523)
    static const quint16 arduino_ch340_vendor_id=0x1A86;
    static const quint16 arduino_ch340_product_id=0x7523;
    QString arduino_port_name;
    bool arduino_is_available;
    QByteArray data;                         // données lues à partir d'Arduino
    QPointer<QMainWindow> m_fenetre;         // fenetre d'affichage (QPointer : sans danger si detruite)
    QByteArray m_tampon;                     // lignes recues en attente (une ligne = "ID:n")
};

#endif // ARDUINO_H
