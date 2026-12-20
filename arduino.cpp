#include "arduino.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QMainWindow>
#include <QStatusBar>
#include <QMessageBox>
#include <QTimer>
#include <utility>

Arduino::Arduino(QObject *parent) : QObject(parent)
{
    // Deux emplacements : Rfid et Cage. Chaque port serie lance update_label() a chaque
    // reception de donnees (signal readyRead).
    for (Liaison &l : m_liaison) {
        l.port = new QSerialPort(this);
        connect(l.port, &QSerialPort::readyRead, this, &Arduino::update_label);
    }

    // Smart Cage : toutes les secondes, l'etat lu dans Oracle est envoye a la carte
    // (envoyerEtatCage() ne fait rien tant que la carte n'est pas reconnue).
    m_timerCage = new QTimer(this);
    connect(m_timerCage, &QTimer::timeout, this, &Arduino::envoyerEtatCage);
    m_timerCage->start(1000);
}

void Arduino::setFenetre(QMainWindow *fenetre)
{
    m_fenetre = fenetre;
}

void Arduino::setAnimalCage(int idAnimal)
{
    m_idAnimalCage = idAnimal;
    m_dernierEtatCage = -1;                 // on renvoie l'etat de ce nouvel animal
}

QString Arduino::getarduino_port_name(Carte carte)
{
    return m_liaison[carte].nom;
}

QSerialPort *Arduino::getserial(Carte carte)
{
    return m_liaison[carte].port;
}

bool Arduino::estConnecte(Carte carte) const
{
    return m_liaison[carte].identifiee && m_liaison[carte].port->isOpen();
}

QString Arduino::erreurArduino(Carte carte) const
{
    return m_liaison[carte].port->errorString();
}

int Arduino::indexDe(const QSerialPort *port) const
{
    return (m_liaison[Cage].port == port) ? Cage : Rfid;
}

// Une ligne reconnue ("ID:n" ou "0"/"1") dit de quelle carte il s'agit : si le port n'est pas
// dans le bon emplacement, on echange les deux emplacements.
void Arduino::assigner(QSerialPort *port, Carte carte)
{
    const int i = indexDe(port);
    if (i != carte) {
        std::swap(m_liaison[i], m_liaison[carte]);
        qDebug() << "carte" << (carte == Rfid ? "RFID" : "Smart Cage")
                 << "reconnue sur" << m_liaison[carte].nom;
    }
    m_liaison[carte].identifiee = true;
}

int Arduino::connect_arduino()
{   // recherche des ports sur lesquels une carte arduino (Uno ou clone CH340) est connectee
    QStringList trouvees;
    foreach (const QSerialPortInfo &serial_port_info, QSerialPortInfo::availablePorts()){
        if (serial_port_info.hasVendorIdentifier() && serial_port_info.hasProductIdentifier()){
            const quint16 v = serial_port_info.vendorIdentifier();
            const quint16 p = serial_port_info.productIdentifier();
            const bool uno   = (v == arduino_uno_vendor_id
                                && (p == arduino_uno_producy_id || p == arduino_uno_producy_id2));
            const bool ch340 = (v == arduino_ch340_vendor_id && p == arduino_ch340_product_id);
            if (uno || ch340)
                trouvees << serial_port_info.portName();
        }
    }
    trouvees.sort();
    qDebug() << "cartes arduino trouvees :" << trouvees;
    if (trouvees.isEmpty()) {
        foreach (const QSerialPortInfo &i, QSerialPortInfo::availablePorts())
            qDebug() << "port vu :" << i.portName() << "vendor" << i.vendorIdentifier()
                     << "product" << i.productIdentifier();
        return -1;
    }
    if (trouvees.size() > 2)
        qDebug() << "plus de 2 cartes branchees : seules les 2 premieres sont utilisees";

    m_dernierEtatCage = -1;                 // les cartes redemarrent a l'ouverture du port : on renvoie l'etat
    int resultat = 0;
    for (int i = 0; i < trouvees.size() && i < 2; ++i) {
        Liaison &l = m_liaison[i];
        l.nom = trouvees.at(i);
        l.tampon.clear();
        l.identifiee = false;
        l.port->setPortName(l.nom);
        if (l.port->open(QSerialPort::ReadWrite)){   // configuration de la communication ( debit...)
            l.port->setBaudRate(QSerialPort::Baud9600);   // debit : 9600 bits/s
            l.port->setDataBits(QSerialPort::Data8);      // longueur des donnees : 8 bits
            l.port->setParity(QSerialPort::NoParity);     // pas de bit de parite
            l.port->setStopBits(QSerialPort::OneStop);    // 1 bit de stop
            l.port->setFlowControl(QSerialPort::NoFlowControl);
        } else {
            qDebug() << "ouverture impossible :" << l.nom << l.port->errorString();
            resultat = 1;
        }
    }
    return resultat;
}

int Arduino::close_arduino()
{
    int resultat = 1;
    for (Liaison &l : m_liaison) {
        if (l.port->isOpen()){
            l.port->close();
            resultat = 0;
        }
        l.identifiee = false;
        l.tampon.clear();
    }
    return resultat;
}

QByteArray Arduino::read_from_arduino(Carte carte)
{
    QSerialPort *port = m_liaison[carte].port;
    if (port->isReadable()){
        return port->readAll();     // recuperer les donnees recues
    }
    return QByteArray();
}

// Envoi vers une carte reconnue seulement : une commande ne doit jamais partir vers la mauvaise carte.
bool Arduino::write_to_arduino(QByteArray d, Carte carte)
{
    Liaison &l = m_liaison[carte];
    if (l.identifiee && l.port->isWritable()){
        return l.port->write(d) == d.size();     // envoyer les donnees a arduino
    }
    qDebug() << "Couldn't write to serial!";
    return false;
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
// ============================================================================
// RECEPTION (slot lance a chaque reception de donnees, quelle que soit la carte)
//   Carte RFID       : "ID:12\n"  -> controlerAcces()
//   Carte Smart Cage : "1\n" / "0\n" -> onPresenceCage()
// ============================================================================
void Arduino::update_label()
{
    QSerialPort *port = qobject_cast<QSerialPort *>(sender());
    if (!port)
        return;

    // les donnees peuvent arriver en plusieurs morceaux
    m_liaison[indexDe(port)].tampon += read_from_arduino(static_cast<Carte>(indexDe(port)));

    while (true) {
        const int i = indexDe(port);        // a relire : assigner() peut echanger les emplacements
        const int pos = m_liaison[i].tampon.indexOf('\n');
        if (pos < 0)                        // une ligne complete = un message
            break;
        const QString ligne = QString::fromUtf8(m_liaison[i].tampon.left(pos)).trimmed();
        m_liaison[i].tampon.remove(0, pos + 1);

        if (ligne.startsWith("ID:")) {
            assigner(port, Rfid);
            controlerAcces(ligne.mid(3).trimmed().toInt());
        } else if (ligne == "0" || ligne == "1") {
            assigner(port, Cage);
            onPresenceCage(ligne.toInt());
        }
    }
}

// ============================================================================
// SCENARIO : CONTROLE D'ACCES RFID
//   Qt -> Arduino : "1" = employe trouve et actif (LED verte + porte ouverte)
//                   "0" = ID introuvable ou employe inactif (LED rouge)
// ============================================================================
void Arduino::controlerAcces(int id)
{
    qDebug() << "ID lu dans la carte :" << id;

    // Chercher l'ID dans la table EMPLOYE (on recupere aussi le statut)
    QSqlQuery query;
    query.prepare("SELECT NOM, PRENOM, STATUT FROM EMPLOYE WHERE ID_EMPLOYR = :id");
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

// ============================================================================
// SCENARIO : SMART CAGE (presence de l'animal id m_idAnimalCage)
// ============================================================================

// ----- ENTREE : Arduino -> Qt -> Oracle (UPDATE) -----
//   La carte envoie "1" (animal present) ou "0" (absent).
void Arduino::onPresenceCage(int presence)
{
    QSqlQuery query;
    query.prepare("UPDATE ANIMAL SET PRESENCE_CAGE = :presence WHERE ID_ANIMAL = :id");
    query.bindValue(":presence", presence);
    query.bindValue(":id", m_idAnimalCage);

    if (query.exec()) {
        qDebug() << "Presence enregistree :" << presence;
        emit presenceCageMiseAJour();       // la fenetre rafraichit la colonne « Presence »
    } else {
        qDebug() << "Erreur SQL (PRESENCE_CAGE) :" << query.lastError().text();
    }
}

// ----- SORTIE : Oracle (SELECT) -> Qt -> Arduino -----
//   Appelee par le timer (1 s). Envoie '1' ou '0' a la carte seulement quand la valeur change :
//   '1' = LED verte + bip court, '0' = LED rouge + 3 bips longs.
void Arduino::envoyerEtatCage()
{
    if (!estConnecte(Cage))                 // carte absente ou pas encore reconnue
        return;

    QSqlQuery query;
    query.prepare("SELECT PRESENCE_CAGE FROM ANIMAL WHERE ID_ANIMAL = :id");
    query.bindValue(":id", m_idAnimalCage);

    if (query.exec() && query.next()) {
        if (query.value(0).isNull())
            return;

        const int presence = query.value(0).toInt();
        if (presence != 0 && presence != 1)
            return;

        if (presence != m_dernierEtatCage
            && write_to_arduino(QByteArray::number(presence), Cage)) {
            m_dernierEtatCage = presence;
            qDebug() << "Etat envoye a la Smart Cage :" << presence;
        }
    } else {
        qDebug() << "Erreur lecture SQL (PRESENCE_CAGE) :" << query.lastError().text();
    }
}
