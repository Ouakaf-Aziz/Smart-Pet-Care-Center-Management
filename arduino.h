#ifndef ARDUINO_H
#define ARDUINO_H

#include <QObject>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QStringList>
#include <QByteArray>
#include <QDebug>
#include <QPointer>
#include <QTimer>
#include <QMessageBox>

class QMainWindow;

// Classe Arduino : communication serie avec les DEUX cartes du projet.
//
//   Carte RFID (controle d'acces)
//     Arduino -> Qt : "ID:12\n"   (l'ID de l'employe lu dans la carte)
//     Qt -> Arduino : "1" = employe trouve et actif   "0" = refuse
//     Tout le scenario (requete SQL, affichage) est dans Arduino::update_label().
//
//   Carte Smart Cage (presence d'un animal)
//     Arduino -> Qt : "1\n" = present   "0\n" = absent   -> Arduino::onPresenceCage() (UPDATE Oracle)
//     Qt -> Arduino : '1' / '0' (etat lu dans Oracle, toutes les 1 s) -> LED + buzzer
//                     Arduino::envoyerEtatCage() (SELECT Oracle)
//
// Les deux cartes sont ouvertes par le meme connect_arduino() et utilisent les memes
// methodes (close / read / write). On n'a pas besoin de savoir quelle carte est sur
// quel port : chaque ligne recue est reconnue par son contenu ("ID:n" ou "0"/"1"),
// et la carte est rangee automatiquement dans le bon emplacement (Rfid ou Cage).
// La classe ne connait pas GSmartPetCare : elle recoit seulement une QMainWindow generique.
class Arduino : public QObject
{
    Q_OBJECT
public:
    enum Carte { Rfid = 0, Cage = 1 };

    explicit Arduino(QObject *parent = nullptr);
    int connect_arduino();                   // ouvre les cartes Arduino branchees (0 = ok, 1 = ouverture impossible, -1 = aucune carte)
    int close_arduino();                     // ferme toutes les connexions
    bool write_to_arduino(QByteArray, Carte carte = Rfid);   // envoyer des donnees vers une carte
    QByteArray read_from_arduino(Carte carte = Rfid);        // recevoir des donnees d'une carte
    QSerialPort* getserial(Carte carte = Rfid);              // accesseur
    QString getarduino_port_name(Carte carte = Rfid);
    bool estConnecte(Carte carte) const;     // carte ouverte ET reconnue (a deja envoye une ligne)
    QString erreurArduino(Carte carte = Rfid) const;
    void setFenetre(QMainWindow *fenetre);   // fenetre ou afficher les resultats (barre d'etat + boite)
    void setAnimalCage(int idAnimal);        // animal suivi par la Smart Cage (7 par defaut)

signals:
    void presenceCageMiseAJour();            // Smart Cage : PRESENCE_CAGE vient de changer dans Oracle (rafraichir l'affichage)

public slots:
    void update_label();                     // lance a chaque reception de donnees (readyRead)

private:
    // affiche le resultat : barre d'etat + boite de message non bloquante
    void afficher(QMessageBox::Icon icone, const QString &statut,
                  const QString &titre, const QString &texte);
    void controlerAcces(int id);             // scenario RFID : ID lu -> EMPLOYE -> reponse "1" / "0"
    void onPresenceCage(int presence);       // scenario Smart Cage, entree : Arduino -> UPDATE ANIMAL.PRESENCE_CAGE
    void envoyerEtatCage();                  // scenario Smart Cage, sortie : SELECT PRESENCE_CAGE -> Arduino (timer 1 s)

    // Une carte = un port serie + son nom + les octets recus en attente
    struct Liaison {
        QSerialPort *port = nullptr;
        QString nom;
        QByteArray tampon;                   // lignes recues en attente
        bool identifiee = false;             // true des qu'une ligne reconnue est arrivee
    };
    Liaison m_liaison[2];                    // indices : Rfid, Cage
    int indexDe(const QSerialPort *port) const;
    void assigner(QSerialPort *port, Carte carte);   // range le port dans l'emplacement de la carte reconnue

    // Uno d'origine (vendor 0x2341 = 9025, product 0x0043 = 67 ou 0x0243)
    static const quint16 arduino_uno_vendor_id=9025;
    static const quint16 arduino_uno_producy_id=67;
    static const quint16 arduino_uno_producy_id2=0x0243;
    // Clone avec puce USB CH340 (vendor 0x1A86, product 0x7523)
    static const quint16 arduino_ch340_vendor_id=0x1A86;
    static const quint16 arduino_ch340_product_id=0x7523;
    QPointer<QMainWindow> m_fenetre;         // fenetre d'affichage (QPointer : sans danger si detruite)

    // Smart Cage
    QTimer *m_timerCage = nullptr;           // lance envoyerEtatCage() toutes les secondes
    int m_idAnimalCage = 7;                  // animal suivi par la cage
    int m_dernierEtatCage = -1;              // dernier etat envoye a la carte (-1 : rien envoye)
};

#endif // ARDUINO_H
