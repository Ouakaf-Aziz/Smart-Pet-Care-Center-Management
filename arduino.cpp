#include "arduino.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QMainWindow>
#include <QStatusBar>
#include <QMessageBox>
#include <QTimer>

Arduino::Arduino(QObject *parent) : QObject(parent)
{
    data = "";
    arduino_port_name = "";
    arduino_is_available = false;
    serial = new QSerialPort(this);
    // update_label() est lance a chaque reception de donnees (signal readyRead)
    connect(serial, &QSerialPort::readyRead, this, &Arduino::update_label);
}

void Arduino::setFenetre(QMainWindow *fenetre)
{
    m_fenetre = fenetre;
}

QString Arduino::getarduino_port_name()
{
    return arduino_port_name;
}

QSerialPort *Arduino::getserial()
{
    return serial;
}

int Arduino::connect_arduino()
{   // recherche du port sur lequel la carte arduino identifiée par arduino_uno_vendor_id
    // est connectée
    foreach (const QSerialPortInfo &serial_port_info, QSerialPortInfo::availablePorts()){
        if (serial_port_info.hasVendorIdentifier() && serial_port_info.hasProductIdentifier()){
            const quint16 v = serial_port_info.vendorIdentifier();
            const quint16 p = serial_port_info.productIdentifier();
            const bool uno   = (v == arduino_uno_vendor_id
                                && (p == arduino_uno_producy_id || p == arduino_uno_producy_id2));
            const bool ch340 = (v == arduino_ch340_vendor_id && p == arduino_ch340_product_id);
            if (uno || ch340) {
                arduino_is_available = true;
                arduino_port_name = serial_port_info.portName();
            }
        }
    }
    qDebug() << "arduino_port_name is :" << arduino_port_name;
    if (!arduino_is_available) {
        foreach (const QSerialPortInfo &i, QSerialPortInfo::availablePorts())
            qDebug() << "port vu :" << i.portName() << "vendor" << i.vendorIdentifier()
                     << "product" << i.productIdentifier();
    }
    if (arduino_is_available){   // configuration de la communication ( débit...)
        serial->setPortName(arduino_port_name);
        if (serial->open(QSerialPort::ReadWrite)){
            serial->setBaudRate(QSerialPort::Baud9600);   // débit : 9600 bits/s
            serial->setDataBits(QSerialPort::Data8);      // longueur des données : 8 bits
            serial->setParity(QSerialPort::NoParity);     // pas de bit de parité
            serial->setStopBits(QSerialPort::OneStop);    // 1 bit de stop
            serial->setFlowControl(QSerialPort::NoFlowControl);
            return 0;
        }
        return 1;
    }
    return -1;
}

int Arduino::close_arduino()
{
    if (serial->isOpen()){
        serial->close();
        return 0;
    }
    return 1;
}

QByteArray Arduino::read_from_arduino()
{
    if (serial->isReadable()){
        data = serial->readAll();   // récupérer les données reçues
        return data;
    }
    return QByteArray();
}

void Arduino::write_to_arduino(QByteArray d)
{
    if (serial->isWritable()){
        serial->write(d);           // envoyer les données à arduino
    } else {
        qDebug() << "Couldn't write to serial!";
    }
}

// Affiche le resultat du controle d'acces : barre d'etat (5 s) + boite de message non bloquante
void Arduino::afficher(QMessageBox::Icon icone, const QString &statut,
                       const QString &titre, const QString &texte)
{
    if (!m_fenetre)
        return;
    m_fenetre->statusBar()->showMessage(statut, 5000);
    auto *boite = new QMessageBox(icone, titre, texte, QMessageBox::Ok, m_fenetre);
    boite->setAttribute(Qt::WA_DeleteOnClose);
    boite->setWindowModality(Qt::NonModal);
    boite->show();
    QTimer::singleShot(4000, boite, &QMessageBox::close);
}

// ============================================================================
// SCENARIO : CONTROLE D'ACCES RFID (slot lance a chaque reception de donnees)
//   Arduino -> Qt : "ID:12\n"   (l'ID de l'employe lu dans la carte)
//   Qt -> Arduino : "1" = employe trouve et actif (LED verte + porte ouverte)
//                   "0" = ID introuvable ou employe inactif (LED rouge)
// ============================================================================
void Arduino::update_label()
{
    m_tampon += read_from_arduino();        // les donnees peuvent arriver en plusieurs morceaux

    while (m_tampon.contains('\n')) {       // une ligne complete = un ID
        int pos = m_tampon.indexOf('\n');
        QString ligne = QString::fromUtf8(m_tampon.left(pos)).trimmed();
        m_tampon.remove(0, pos + 1);

        if (!ligne.startsWith("ID:"))
            continue;
        int id = ligne.mid(3).trimmed().toInt();
        qDebug() << "ID lu dans la carte :" << id;

        // Chercher l'ID dans la table EMPLOYE (on recupere aussi le statut)
        QSqlQuery query;
        query.prepare("SELECT NOM, PRENOM, STATUT FROM EMPLOYE WHERE ID_EMPLOYE = :id");
        query.bindValue(":id", id);

        const bool requeteOk = (id > 0) && query.exec();
        if (query.lastError().isValid())
            qDebug() << "Erreur SQL :" << query.lastError().text();

        if (requeteOk && query.next()) {
            const QString nomComplet = query.value(1).toString().trimmed() + " "
                                     + query.value(0).toString().trimmed();
            const bool actif = query.value(2).toString().trimmed()
                                   .compare("Actif", Qt::CaseInsensitive) == 0;
            if (actif) {
                // CAS 1 : id trouve et employe actif
                write_to_arduino("1");
                afficher(QMessageBox::Information,
                    "Acc\u00e8s autoris\u00e9 : " + nomComplet,
                    "Acc\u00e8s autoris\u00e9",
                    QString("ID %1 trouv\u00e9.\n\nBienvenue %2.\nL'employ\u00e9 est actif : la porte s'ouvre.")
                        .arg(id).arg(nomComplet));
            } else {
                // CAS 2 : id trouve mais employe inactif
                write_to_arduino("0");      // meme reaction Arduino que "id non trouve" : LED rouge
                afficher(QMessageBox::Warning,
                    "Acc\u00e8s refus\u00e9 (employ\u00e9 inactif) : " + nomComplet,
                    "Acc\u00e8s refus\u00e9 : employ\u00e9 inactif",
                    QString("ID %1 trouv\u00e9 (%2), mais cet employ\u00e9 est inactif.\n\nLa porte reste ferm\u00e9e.")
                        .arg(id).arg(nomComplet));
            }
        } else {
            // CAS 3 : id non trouve dans la table EMPLOYE (ou carte vide / illisible)
            write_to_arduino("0");
            afficher(QMessageBox::Critical,
                "Acc\u00e8s refus\u00e9 : ID " + QString::number(id) + " introuvable",
                "Acc\u00e8s refus\u00e9 : ID introuvable",
                id > 0 ? QString("L'ID %1 n'existe pas dans la base des employ\u00e9s.\n\nLa porte reste ferm\u00e9e.").arg(id)
                       : QString("Carte vide ou illisible (aucun ID valide).\n\nLa porte reste ferm\u00e9e."));
        }
    }
}
