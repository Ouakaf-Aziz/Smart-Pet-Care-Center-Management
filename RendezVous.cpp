#include "RendezVous.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

#include <QApplication>
#include <QCalendarWidget>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSet>
#include <QSpinBox>
#include <QSslSocket>
#include <QTableWidget>
#include <QTextCharFormat>
#include <QTimeEdit>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <QVector>
#include <algorithm>

// ===========================================================================
//  Plan du fichier
//    1. Outils internes (namespace anonyme)        6. Lectures SQL : afficher (recherche + tri), listes
//    2. Constructeurs                              7. Statistiques
//    3. CRUD : ajouter / modifier / supprimer /    8. Confirmation des rendez-vous (bouton « Confirmer RDV »)
//       confirmer / charger                        9. Calendrier intelligent (créneaux libres, conflits)
//    4. Petits outils : estConfirme, niveauPriorite 10. Vérification de l'e-mail par code (SMTP)
//    5. Métiers de l'objet : conflits, decrire
// ===========================================================================

QString RendezVous::derniereErreur;

// ===========================================================================
//   Outils internes (fonctions simples, réservées à ce fichier)
// ===========================================================================
namespace {

// Indices des colonnes renvoyées par RendezVous::afficher()
enum Champ { cId, cPriorite, cDuree, cType, cSalle, cHeure, cDate,
             cNomAnimal, cIdAnimal, cIdEmploye, cNomEmploye, cStatut };

// Réglages du calendrier intelligent (à adapter aux horaires de la clinique)
const QTime HEURE_OUVERTURE(8, 0);
const QTime HEURE_FERMETURE(18, 0);
const QTime PAUSE_DEBUT(12, 0);
const QTime PAUSE_FIN(13, 0);
const int   PAS_MINUTES = 15;          // un créneau peut commencer toutes les 15 minutes
const int   JOURS_RECHERCHE = 30;      // les créneaux sont cherchés sur 30 jours (7 si urgent)
// Les dimanches sont ignorés (voir creneauxLibres)

QString fr(const char *texte) { return QString::fromUtf8(texte); }

QString formaterId(int id) { return QString("%1").arg(id, 2, 10, QChar('0')); }

int idNumerique(const QString &texte)
{
    QString chiffres;
    for (const QChar ch : texte)
        if (ch.isDigit()) chiffres += ch;
    return chiffres.toInt();
}

bool estAnnule(const QString &statut) { return statut.trimmed().toLower().startsWith("annul"); }

// Ligne renvoyée par RendezVous::afficher()  ->  objet RendezVous
RendezVous rdvDe(const QStringList &l)
{
    RendezVous r(l[cId].toInt(), l[cPriorite], l[cDuree].toInt(), l[cType], l[cSalle].trimmed(),
                 QTime::fromString(l[cHeure], "HH:mm"), QDate::fromString(l[cDate], "dd/MM/yyyy"),
                 l[cIdAnimal].toInt(), l[cIdEmploye].toInt());
    r.setStatut(l[cStatut]);
    return r;
}

bool estUrgent(const QString &priorite)
{
    const QString p = priorite.toLower();
    return p.contains("urgent") && !p.contains("pas") && !p.contains("non");
}

QDateTime debutDe(const QStringList &l)
{
    return QDateTime(QDate::fromString(l[cDate], "dd/MM/yyyy"), QTime::fromString(l[cHeure], "HH:mm"));
}

QDateTime finDe(const QStringList &l) { return debutDe(l).addSecs(l[cDuree].toInt() * 60); }

bool chevauche(const QDateTime &a1, const QDateTime &a2, const QDateTime &b1, const QDateTime &b2)
{
    return a1 < b2 && b1 < a2;
}

// Ressources partagées par deux rendez-vous (salle, employé, animal)
QStringList raisonsConflit(const QStringList &a, const QStringList &b)
{
    QStringList r;
    if (!a[cSalle].trimmed().isEmpty() && a[cSalle].trimmed() == b[cSalle].trimmed())
        r << fr("salle ") + a[cSalle].trimmed();
    if (!a[cIdEmploye].isEmpty() && a[cIdEmploye] == b[cIdEmploye])
        r << fr("employé ") + (a[cNomEmploye].isEmpty() ? a[cIdEmploye] : a[cNomEmploye]);
    if (!a[cIdAnimal].isEmpty() && a[cIdAnimal] == b[cIdAnimal])
        r << fr("animal ") + (a[cNomAnimal].isEmpty() ? a[cIdAnimal] : a[cNomAnimal]);
    return r;
}

// Deux rendez-vous sont en conflit s'ils se chevauchent dans le temps ET partagent une ressource
bool enConflit(const QStringList &a, const QStringList &b)
{
    if (a[cId] == b[cId] || estAnnule(a[cStatut]) || estAnnule(b[cStatut]))
        return false;
    if (!debutDe(a).isValid() || !debutDe(b).isValid())
        return false;
    return chevauche(debutDe(a), finDe(a), debutDe(b), finDe(b)) && !raisonsConflit(a, b).isEmpty();
}

// Le créneau [debut, fin] tient-il dans les horaires de la clinique (ouverture, pause, dimanche) ?
bool dansHoraires(const QDateTime &debut, const QDateTime &fin, bool pauseOk)
{
    if (!debut.isValid() || debut.date() != fin.date() || debut.date().dayOfWeek() == Qt::Sunday)
        return false;
    if (debut.time() < HEURE_OUVERTURE || fin.time() > HEURE_FERMETURE)
        return false;
    if (!pauseOk && chevauche(debut, fin, QDateTime(debut.date(), PAUSE_DEBUT),
                              QDateTime(debut.date(), PAUSE_FIN)))
        return false;
    return true;
}

// Histogramme horizontal dessiné dans un QPixmap (pas besoin de module Qt Charts)
QPixmap dessinerHistogramme(const QString &titre, const QList<QPair<QString, int>> &donnees,
                            const QColor &couleur, qreal dpr)
{
    const int largeur = 440, marge = 12, hTitre = 32, hLigne = 28, largeurLabel = 120, largeurValeur = 70;
    const int hauteur = hTitre + qMax(1, donnees.size()) * hLigne + marge;

    QPixmap pm(QSize(largeur, hauteur) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::white);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    QFont police = p.font();
    police.setBold(true);
    police.setPointSize(11);
    p.setFont(police);
    p.setPen(QColor("#1B5E4B"));
    p.drawText(QRect(marge, 6, largeur - 2 * marge, hTitre - 6), Qt::AlignVCenter | Qt::AlignLeft, titre);

    police.setBold(false);
    police.setPointSize(9);
    p.setFont(police);
    const QFontMetrics fm(police);

    if (donnees.isEmpty()) {
        p.setPen(QColor("#9CA3AF"));
        p.drawText(QRect(marge, hTitre, largeur - 2 * marge, hLigne), Qt::AlignVCenter, fr("Aucune donnée"));
        return pm;
    }

    int maxi = 1, total = 0;
    for (const auto &d : donnees) { maxi = qMax(maxi, d.second); total += d.second; }

    const int zoneBarre = largeur - 2 * marge - largeurLabel - largeurValeur;
    int y = hTitre;
    for (const auto &d : donnees) {
        p.setPen(QColor("#1F2A37"));
        p.drawText(QRect(marge, y, largeurLabel - 6, hLigne), Qt::AlignVCenter | Qt::AlignLeft,
                   fm.elidedText(d.first, Qt::ElideRight, largeurLabel - 10));

        const int w = qMax(4, int(zoneBarre * double(d.second) / maxi));
        p.setPen(Qt::NoPen);
        p.setBrush(couleur);
        p.drawRoundedRect(QRect(marge + largeurLabel, y + 6, w, hLigne - 12), 4, 4);

        p.setPen(QColor("#4B5563"));
        const int pct = total > 0 ? qRound(100.0 * d.second / total) : 0;
        p.drawText(QRect(marge + largeurLabel + w + 6, y, largeurValeur + zoneBarre - w, hLigne),
                   Qt::AlignVCenter | Qt::AlignLeft, QString("%1  (%2%)").arg(d.second).arg(pct));
        y += hLigne;
    }
    return pm;
}

} // namespace

// ==================== 2. CONSTRUCTEURS ====================
RendezVous::RendezVous()
    : id(0), duree(0), idAnimal(0), idEmploye(0)
{
}

RendezVous::RendezVous(int id, const QString &priorite, int duree, const QString &type,
                       const QString &salle, const QTime &heure, const QDate &date,
                       int idAnimal, int idEmploye)
    : id(id), priorite(priorite), duree(duree), type(type), salle(salle),
    heure(heure), date(date), idAnimal(idAnimal), idEmploye(idEmploye)
{
}

// Rendez-vous d'un animal (utilisé par l'historique des services rendus, module Service)
QVector<RendezVous> RendezVous::rendezVousAnimal(int idAnimal)
{
    QVector<RendezVous> liste;
    QSqlQuery query;
    query.prepare("SELECT ID_RDV, DATE_RDV, TYPE_RDV FROM RENDEZ_VOUS "
                  "WHERE ID_ANIMAL = :animal ORDER BY DATE_RDV DESC, HEURE_RDV DESC, ID_RDV DESC");
    query.bindValue(":animal", idAnimal);
    if (!query.exec()) {
        qDebug() << "RDV ANIMAL :" << query.lastError().text();
        return liste;
    }
    while (query.next()) {
        RendezVous v;
        v.id   = query.value(0).toInt();
        v.date = query.value(1).toDate();
        v.type = query.value(2).toString();
        liste.append(v);
    }
    return liste;
}

// ==================== 3. CRUD : AJOUTER ====================
bool RendezVous::ajouter() const
{
    QSqlQuery query;

    // HEURE_RDV est une colonne DATE : on y stocke la date + l'heure.
    // STATUT_RDV est obligatoire (NOT NULL) : « en attente » par défaut à l'ajout (voir l'attribut statut).
    query.prepare("INSERT INTO RENDEZ_VOUS "
                  "(ID_RDV, PRIORITE, DUREE_RDV, TYPE_RDV, SALLE, HEURE_RDV, DATE_RDV, "
                  "ID_ANIMAL, ID_EMPLOYE, STATUT_RDV) "
                  "VALUES (:id, :priorite, :duree, :type, :salle, "
                  "TO_DATE(:heure, 'YYYY-MM-DD HH24:MI'), TO_DATE(:date, 'YYYY-MM-DD'), "
                  ":animal, :employe, :statut)");
    query.bindValue(":id", id);
    query.bindValue(":priorite", priorite);
    query.bindValue(":duree", duree);
    query.bindValue(":type", type);
    query.bindValue(":salle", salle);
    query.bindValue(":heure", date.toString("yyyy-MM-dd") + " " + heure.toString("HH:mm"));
    query.bindValue(":date", date.toString("yyyy-MM-dd"));
    query.bindValue(":animal", idAnimal);
    query.bindValue(":employe", idEmploye);
    query.bindValue(":statut", statut);

    if (query.exec())
        return true;

    derniereErreur = query.lastError().text();
    qDebug() << "INSERT RENDEZ_VOUS :" << derniereErreur;
    return false;
}

// ==================== MODIFIER ====================
bool RendezVous::modifier() const
{
    QSqlQuery query;

    query.prepare("UPDATE RENDEZ_VOUS SET "
                  "PRIORITE = :priorite, DUREE_RDV = :duree, TYPE_RDV = :type, SALLE = :salle, "
                  "HEURE_RDV = TO_DATE(:heure, 'YYYY-MM-DD HH24:MI'), "
                  "DATE_RDV = TO_DATE(:date, 'YYYY-MM-DD'), "
                  "ID_ANIMAL = :animal, ID_EMPLOYE = :employe "
                  "WHERE ID_RDV = :id");
    query.bindValue(":priorite", priorite);
    query.bindValue(":duree", duree);
    query.bindValue(":type", type);
    query.bindValue(":salle", salle);
    query.bindValue(":heure", date.toString("yyyy-MM-dd") + " " + heure.toString("HH:mm"));
    query.bindValue(":date", date.toString("yyyy-MM-dd"));
    query.bindValue(":animal", idAnimal);
    query.bindValue(":employe", idEmploye);
    query.bindValue(":id", id);

    if (!query.exec()) {
        derniereErreur = query.lastError().text();
        qDebug() << "UPDATE RENDEZ_VOUS :" << derniereErreur;
        return false;
    }
    if (query.numRowsAffected() == 0) {
        derniereErreur = "Rendez-vous introuvable.";
        return false;
    }
    return true;
}

// ==================== SUPPRIMER ====================
bool RendezVous::supprimer() const
{
    QSqlQuery query;
    query.prepare("DELETE FROM RENDEZ_VOUS WHERE ID_RDV = :id");
    query.bindValue(":id", id);

    if (!query.exec()) {
        derniereErreur = query.lastError().text();
        qDebug() << "DELETE RENDEZ_VOUS :" << derniereErreur;
        return false;
    }
    if (query.numRowsAffected() == 0) {
        derniereErreur = "Rendez-vous introuvable.";
        return false;
    }
    return true;
}

// ==================== CONFIRMER ====================
// Passe le statut du rendez-vous à « confirmé » (bouton « Confirmer RDV »).
bool RendezVous::confirmer() const
{
    QSqlQuery query;
    query.prepare("UPDATE RENDEZ_VOUS SET STATUT_RDV = :statut WHERE ID_RDV = :id");
    query.bindValue(":statut", fr("confirmé"));   // si une contrainte CHECK impose une autre valeur, changez-la ici
    query.bindValue(":id", id);

    if (!query.exec()) {
        derniereErreur = query.lastError().text();
        qDebug() << "CONFIRMER RENDEZ_VOUS :" << derniereErreur;
        return false;
    }
    if (query.numRowsAffected() == 0) {
        derniereErreur = "Rendez-vous introuvable.";
        return false;
    }
    return true;
}

// ==================== CHARGER ====================
// Remplit l'objet avec le rendez-vous « idRdv » lu dans la table RENDEZ_VOUS.
bool RendezVous::charger(int idRdv)
{
    QSqlQuery query;
    query.prepare("SELECT PRIORITE, DUREE_RDV, TYPE_RDV, SALLE, TO_CHAR(HEURE_RDV, 'HH24:MI'), "
                  "DATE_RDV, ID_ANIMAL, ID_EMPLOYE, STATUT_RDV "
                  "FROM RENDEZ_VOUS WHERE ID_RDV = :id");
    query.bindValue(":id", idRdv);

    if (!query.exec()) {
        derniereErreur = query.lastError().text();
        qDebug() << "SELECT RENDEZ_VOUS (charger) :" << derniereErreur;
        return false;
    }
    if (!query.next()) {
        derniereErreur = "Rendez-vous introuvable.";
        return false;
    }

    QDate d = query.value(5).toDate();
    if (!d.isValid())
        d = query.value(5).toDateTime().date();

    id        = idRdv;
    priorite  = query.value(0).toString();
    duree     = query.value(1).toInt();
    type      = query.value(2).toString();
    salle     = query.value(3).toString();
    heure     = QTime::fromString(query.value(4).toString(), "HH:mm");
    date      = d;
    idAnimal  = query.value(6).toInt();
    idEmploye = query.value(7).toInt();
    statut    = query.value(8).toString();
    return true;
}

// ==================== 4. PETITS OUTILS ====================
bool RendezVous::estConfirme(const QString &statut)
{
    return statut.trimmed().toLower().startsWith("confirm");
}

int RendezVous::niveauPriorite(const QString &priorite)
{
    const QString p = priorite.trimmed().toLower();
    if (!p.contains("urgent") || p.contains("pas") || p.contains("non"))
        return 0;
    return p.startsWith("tr") ? 2 : 1;      // « trés urgent » / « très urgent » = 2, « urgent » = 1
}

// ==================== 5. MÉTIERS DE L'OBJET ====================
// Texte court qui décrit le rendez-vous (utilisé dans l'e-mail de vérification)
QString RendezVous::decrire() const
{
    return fr("RDV %1 : %2, le %3 à %4 (%5 min), salle %6")
        .arg(formaterId(id), type, date.toString("dd/MM/yyyy"), heure.toString("HH:mm"))
        .arg(duree).arg(salle);
}

// Conflits (blocage à l'ajout / à la modification)
QStringList RendezVous::conflits() const
{
    // Même ordre de colonnes que afficher() (voir l'énumération Champ)
    const QStringList moi = { QString::number(id), priorite, QString::number(duree), type, salle,
                              heure.toString("HH:mm"), date.toString("dd/MM/yyyy"), QString(),
                              QString::number(idAnimal), QString::number(idEmploye), QString(), statut };
    QStringList messages;
    for (const QStringList &l : afficher()) {
        if (!enConflit(l, moi))
            continue;
        messages << fr("RDV %1 (%2, le %3 de %4 à %5) : %6")
                        .arg(formaterId(l[cId].toInt()), l[cType], l[cDate], l[cHeure],
                             finDe(l).time().toString("HH:mm"), raisonsConflit(l, moi).join(", "));
    }
    return messages;
}

// ==================== 6. LECTURES SQL : AFFICHER (recherche + tri en SQL) ====================
QList<QStringList> RendezVous::afficher(const QString &recherche, Tri tri)
{
    QList<QStringList> liste;
    derniereErreur.clear();      // une liste vide = « aucun résultat », pas une ancienne erreur

    // --- Recherche par nom d'animal : WHERE ... LIKE (sans majuscules ni accents) ---
    // Le texte saisi est mis en majuscules sans accents ici ; côté Oracle, CONVERT(..., 'US7ASCII')
    // enlève les accents du nom de l'animal. Les caractères % _ \ saisis sont protégés (ESCAPE).
    QString terme = recherche.normalized(QString::NormalizationForm_D);
    terme.remove(QRegularExpression("[\\p{Mn}]"));
    terme = terme.trimmed().toUpper();
    terme.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");

    // --- Tri : ORDER BY (liste fixe, jamais de texte saisi dans la requête) ---
    QString orderBy;
    switch (tri) {
    case ParDate:     orderBy = "r.DATE_RDV ASC, TO_CHAR(r.HEURE_RDV, 'HH24:MI') ASC, r.ID_RDV ASC"; break;
    case ParHeure:    orderBy = "TO_CHAR(r.HEURE_RDV, 'HH24:MI') ASC, r.DATE_RDV ASC, r.ID_RDV ASC"; break;
    case ParAnimal:   orderBy = "UPPER(CONVERT(a.NOM_ANIMAL, 'US7ASCII')) ASC NULLS FIRST, r.ID_RDV ASC"; break;
    case ParPriorite: orderBy = "CASE WHEN UPPER(CONVERT(r.PRIORITE, 'US7ASCII')) LIKE 'TR%URGENT%' THEN 0 "
                       "WHEN UPPER(CONVERT(r.PRIORITE, 'US7ASCII')) LIKE '%URGENT%' THEN 1 "
                       "ELSE 2 END ASC, r.ID_RDV ASC"; break;
    case ParDuree:    orderBy = "r.DUREE_RDV ASC, r.ID_RDV ASC"; break;
    case ParId:
    default:          orderBy = "r.ID_RDV ASC"; break;
    }

    QString sql = "SELECT r.ID_RDV, r.PRIORITE, r.DUREE_RDV, r.TYPE_RDV, r.SALLE, "
                  "TO_CHAR(r.HEURE_RDV, 'HH24:MI'), r.DATE_RDV, a.NOM_ANIMAL, "
                  "r.ID_ANIMAL, r.ID_EMPLOYE, TRIM(e.NOM || ' ' || e.PRENOM), r.STATUT_RDV "
                  "FROM RENDEZ_VOUS r "
                  "LEFT JOIN ANIMAL a ON a.ID_ANIMAL = r.ID_ANIMAL "
                  "LEFT JOIN EMPLOYE e ON e.ID_EMPLOYE = r.ID_EMPLOYE ";
    if (!terme.isEmpty())
        sql += "WHERE UPPER(CONVERT(a.NOM_ANIMAL, 'US7ASCII')) LIKE :recherche ESCAPE '\\' ";
    sql += "ORDER BY " + orderBy;

    QSqlQuery query;
    query.prepare(sql);
    if (!terme.isEmpty())
        query.bindValue(":recherche", "%" + terme + "%");

    if (!query.exec()) {
        derniereErreur = query.lastError().text();
        qDebug() << "SELECT RENDEZ_VOUS :" << derniereErreur;
        return liste;
    }

    while (query.next()) {
        QDate d = query.value(6).toDate();
        if (!d.isValid())
            d = query.value(6).toDateTime().date();

        QStringList ligne;
        for (int i = 0; i < 6; ++i)
            ligne << query.value(i).toString();         // ID, priorité, durée, type, salle, heure
        ligne << d.toString("dd/MM/yyyy")
              << query.value(7).toString()               // nom de l'animal
              << query.value(8).toString()               // ID_ANIMAL
              << query.value(9).toString()               // ID_EMPLOYE
              << query.value(10).toString()              // nom de l'employé
              << query.value(11).toString();             // statut (en attente / confirmé)
        liste.append(ligne);
    }
    return liste;
}

// ==================== OUTILS ====================
bool RendezVous::animalExiste(int id)
{
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM ANIMAL WHERE ID_ANIMAL = :id");
    query.bindValue(":id", id);
    if (query.exec() && query.next())
        return query.value(0).toInt() > 0;
    derniereErreur = query.lastError().text();
    return false;
}

bool RendezVous::employeExiste(int id)
{
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM EMPLOYE WHERE ID_EMPLOYE = :id");
    query.bindValue(":id", id);
    if (query.exec() && query.next())
        return query.value(0).toInt() > 0;
    derniereErreur = query.lastError().text();
    return false;
}

int RendezVous::prochainId()
{
    QSqlQuery query;
    if (query.exec("SELECT NVL(MAX(ID_RDV), 0) + 1 FROM RENDEZ_VOUS") && query.next())
        return query.value(0).toInt();
    derniereErreur = query.lastError().text();
    return 1;
}

QList<QPair<int, QString>> RendezVous::listerAnimaux()
{
    QList<QPair<int, QString>> liste;
    QSqlQuery query;
    if (!query.exec("SELECT ID_ANIMAL, NOM_ANIMAL FROM ANIMAL ORDER BY NOM_ANIMAL")) {
        derniereErreur = query.lastError().text();
        qDebug() << "SELECT ANIMAL :" << derniereErreur;
        return liste;
    }
    while (query.next())
        liste.append({ query.value(0).toInt(), query.value(1).toString() });
    return liste;
}

QList<QPair<int, QString>> RendezVous::listerEmployes()
{
    QList<QPair<int, QString>> liste;
    QSqlQuery query;
    if (!query.exec("SELECT ID_EMPLOYE, TRIM(NOM || ' ' || PRENOM) FROM EMPLOYE ORDER BY NOM, PRENOM")) {
        derniereErreur = query.lastError().text();
        qDebug() << "SELECT EMPLOYE :" << derniereErreur;
        return liste;
    }
    while (query.next())
        liste.append({ query.value(0).toInt(), query.value(1).toString() });
    return liste;
}

QStringList RendezVous::listerSalles()
{
    QStringList liste;
    QSqlQuery query;
    if (!query.exec("SELECT DISTINCT SALLE FROM RENDEZ_VOUS WHERE SALLE IS NOT NULL ORDER BY SALLE")) {
        derniereErreur = query.lastError().text();
        qDebug() << "SELECT SALLE :" << derniereErreur;
        return liste;
    }
    while (query.next())
        liste << query.value(0).toString();
    return liste;
}

QList<QPair<QString, int>> RendezVous::compterPar(const QString &colonne)
{
    QList<QPair<QString, int>> liste;

    // Le nom de colonne ne peut pas être un paramètre lié : liste blanche contre l'injection SQL
    static const QStringList autorisees = { "TYPE_RDV", "PRIORITE", "SALLE", "STATUT_RDV" };
    if (!autorisees.contains(colonne)) {
        derniereErreur = "Colonne non autorisée : " + colonne;
        return liste;
    }

    QSqlQuery query;
    if (!query.exec("SELECT NVL(" + colonne + ", '(vide)'), COUNT(*) FROM RENDEZ_VOUS "
                                              "GROUP BY " + colonne + " ORDER BY COUNT(*) DESC")) {
        derniereErreur = query.lastError().text();
        qDebug() << "STATS RENDEZ_VOUS :" << derniereErreur;
        return liste;
    }
    while (query.next())
        liste.append({ query.value(0).toString(), query.value(1).toInt() });
    return liste;
}

QString RendezVous::getDerniereErreur()
{
    return derniereErreur;
}

// ===========================================================================
//                  7. STATISTIQUES (bouton « Statistiques »)
// ===========================================================================
QList<QPair<QString, int>> RendezVous::compterParMois()
{
    QList<QPair<QString, int>> liste;
    QSqlQuery query;
    if (!query.exec("SELECT TO_CHAR(DATE_RDV, 'YYYY-MM'), COUNT(*) FROM RENDEZ_VOUS "
                    "WHERE DATE_RDV IS NOT NULL "
                    "GROUP BY TO_CHAR(DATE_RDV, 'YYYY-MM') ORDER BY 1")) {
        derniereErreur = query.lastError().text();
        qDebug() << "STATS MOIS RENDEZ_VOUS :" << derniereErreur;
        return liste;
    }
    while (query.next()) {
        const QStringList an_mois = query.value(0).toString().split('-');   // « 2026-11 » -> « 11/2026 »
        const QString libelle = an_mois.size() == 2 ? an_mois[1] + "/" + an_mois[0] : query.value(0).toString();
        liste.append({ libelle, query.value(1).toInt() });
    }
    return liste;
}

// Chiffres clés affichés en haut de la fenêtre des statistiques
QList<QPair<QString, QString>> RendezVous::indicateurs()
{
    QSqlQuery query;
    if (!query.exec("SELECT COUNT(*), "
                    "SUM(CASE WHEN LOWER(STATUT_RDV) LIKE 'confirm%' THEN 1 ELSE 0 END), "
                    "SUM(CASE WHEN DATE_RDV = TRUNC(SYSDATE) THEN 1 ELSE 0 END), "
                    "SUM(CASE WHEN DATE_RDV >= TRUNC(SYSDATE) THEN 1 ELSE 0 END), "
                    "NVL(ROUND(AVG(DUREE_RDV), 1), 0) "
                    "FROM RENDEZ_VOUS") || !query.next()) {
        derniereErreur = query.lastError().text();
        qDebug() << "INDICATEURS RENDEZ_VOUS :" << derniereErreur;
        return {};
    }

    const int total     = query.value(0).toInt();
    const int confirmes = query.value(1).toInt();
    const int aujourdhui = query.value(2).toInt();
    const int aVenir    = query.value(3).toInt();
    const double dureeMoy = query.value(4).toDouble();
    const int taux = total > 0 ? qRound(100.0 * confirmes / total) : 0;

    return {
        { fr("Total"),             QString::number(total) },
        { fr("Confirmés"),         QString("%1 (%2%)").arg(confirmes).arg(taux) },
        { fr("En attente"),        QString::number(total - confirmes) },
        { fr("Aujourd'hui"),       QString::number(aujourdhui) },
        { fr("À venir"),           QString::number(aVenir) },
        { fr("Durée moyenne"),     QString("%1 min").arg(dureeMoy, 0, 'f', 1) },
    };
}

void RendezVous::afficherStatistiques(QWidget *parent)
{
    const QList<QPair<QString, QString>> chiffres = indicateurs();
    if (chiffres.isEmpty()) {
        QMessageBox::warning(parent, "Statistiques",
                             fr("Impossible de calculer les statistiques :\n") + derniereErreur);
        return;
    }
    if (chiffres.first().second == "0") {
        QMessageBox::information(parent, "Statistiques", fr("Aucun rendez-vous enregistré pour le moment."));
        return;
    }

    const qreal dpr = parent ? parent->devicePixelRatioF() : 1.0;

    QDialog dlg(parent);
    dlg.setWindowTitle(fr("Statistiques des rendez-vous"));
    dlg.resize(1000, 720);
    dlg.setStyleSheet("QDialog { background:#F4F7F6; }");

    auto *racine = new QVBoxLayout(&dlg);
    racine->setContentsMargins(16, 16, 16, 12);
    racine->setSpacing(12);

    auto *titre = new QLabel(fr("Statistiques des rendez-vous"), &dlg);
    titre->setStyleSheet("font-size:16pt; font-weight:bold; color:#1B5E4B;");
    racine->addWidget(titre);

    // ----- Cartes des chiffres clés -----
    auto *ligneCartes = new QHBoxLayout;
    ligneCartes->setSpacing(10);
    for (const auto &c : chiffres) {
        auto *carte = new QFrame(&dlg);
        carte->setStyleSheet("QFrame { background:white; border:1px solid #CBD5D3; border-radius:10px; }"
                             "QLabel { border:none; background:transparent; }");
        auto *lc = new QVBoxLayout(carte);
        lc->setContentsMargins(12, 10, 12, 10);
        lc->setSpacing(2);
        auto *valeur = new QLabel(c.second, carte);
        valeur->setAlignment(Qt::AlignCenter);
        valeur->setStyleSheet("font-size:17pt; font-weight:bold; color:#0F766E;");
        auto *libelle = new QLabel(c.first, carte);
        libelle->setAlignment(Qt::AlignCenter);
        libelle->setStyleSheet("font-size:9pt; color:#6B7A78;");
        lc->addWidget(valeur);
        lc->addWidget(libelle);
        ligneCartes->addWidget(carte, 1);
    }
    racine->addLayout(ligneCartes);

    // ----- Histogrammes -----
    const struct { const char *titre; const char *colonne; const char *couleur; } blocs[] = {
        { "Par type",     "TYPE_RDV",   "#0F766E" },
        { "Par priorité", "PRIORITE",   "#F28C28" },
        { "Par salle",    "SALLE",      "#2F6FB3" },
        { "Par statut",   "STATUT_RDV", "#1B5E4B" },
    };

    auto *zone = new QScrollArea(&dlg);
    zone->setWidgetResizable(true);
    zone->setFrameShape(QFrame::NoFrame);
    auto *contenu = new QWidget;
    contenu->setStyleSheet("background:transparent;");
    auto *grille = new QGridLayout(contenu);
    grille->setSpacing(12);

    int i = 0;
    for (const auto &b : blocs) {
        const auto donnees = compterPar(b.colonne);
        if (donnees.isEmpty() && !derniereErreur.isEmpty()) {
            QMessageBox::warning(parent, "Statistiques",
                                 fr("Impossible de calculer les statistiques :\n") + derniereErreur);
            return;
        }
        auto *img = new QLabel(contenu);
        img->setPixmap(dessinerHistogramme(fr(b.titre), donnees, QColor(b.couleur), dpr));
        img->setStyleSheet("background:white; border:1px solid #CBD5D3; border-radius:10px; padding:4px;");
        img->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        grille->addWidget(img, i / 2, i % 2);
        ++i;
    }
    {
        auto *img = new QLabel(contenu);
        img->setPixmap(dessinerHistogramme(fr("Par mois"), compterParMois(), QColor("#8E5BB5"), dpr));
        img->setStyleSheet("background:white; border:1px solid #CBD5D3; border-radius:10px; padding:4px;");
        img->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        grille->addWidget(img, i / 2, i % 2);
    }
    grille->setRowStretch(grille->rowCount(), 1);
    grille->setColumnStretch(2, 1);
    zone->setWidget(contenu);
    racine->addWidget(zone, 1);

    auto *fermer = new QPushButton("Fermer", &dlg);
    fermer->setCursor(Qt::PointingHandCursor);
    fermer->setMinimumHeight(36);
    fermer->setStyleSheet("QPushButton { background:#0F766E; color:white; border:none; border-radius:6px;"
                          " padding:0 22px; font-weight:bold; } QPushButton:hover { background:#0C5F58; }");
    QObject::connect(fermer, &QPushButton::clicked, &dlg, &QDialog::accept);
    auto *bas = new QHBoxLayout;
    bas->addStretch();
    bas->addWidget(fermer);
    racine->addLayout(bas);

    dlg.exec();
}

// ===========================================================================
//             8. CONFIRMATION (bouton « Confirmer RDV »)
// ===========================================================================

// Colore en vert les rendez-vous confirmés du tableau (l'état est relu dans la base)
void RendezVous::colorerStatuts(QTableWidget *table)
{
    if (!table)
        return;

    QMap<int, QString> statuts;
    for (const QStringList &l : afficher())
        statuts[l[cId].toInt()] = l[cStatut];

    for (int r = 0; r < table->rowCount(); ++r) {
        QTableWidgetItem *itemId = table->item(r, 0);
        if (!itemId)
            continue;

        const QString statut = statuts.value(idNumerique(itemId->text()));
        const bool confirme = estConfirme(statut);
        const QBrush fond = confirme ? QBrush(QColor("#DDF3E4")) : QBrush();   // pinceau vide = couleur normale

        for (int c = 0; c < table->columnCount(); ++c)
            if (QTableWidgetItem *it = table->item(r, c))
                it->setBackground(fond);

        QFont f = itemId->font();
        f.setBold(confirme);
        itemId->setFont(f);
        itemId->setToolTip(fr("Statut : ") + (statut.isEmpty() ? fr("en attente") : statut));
    }
}

bool RendezVous::confirmerRdv(QWidget *page)
{
    auto *table = page ? page->findChild<QTableWidget *>("tableWidgetRdv") : nullptr;
    if (!table) {
        QMessageBox::warning(page, "Confirmer RDV", fr("Le tableau des rendez-vous est introuvable."));
        return false;
    }

    // Lignes sélectionnées -> identifiants des rendez-vous
    QSet<int> lignes;
    for (QTableWidgetItem *it : table->selectedItems())
        lignes.insert(it->row());
    QList<int> ids;
    for (int r : lignes)
        if (table->item(r, 0))
            ids << idNumerique(table->item(r, 0)->text());
    std::sort(ids.begin(), ids.end());

    if (ids.isEmpty()) {
        QMessageBox::information(page, "Confirmer RDV",
                                 fr("Sélectionnez d'abord un rendez-vous dans le tableau, "
                                    "puis cliquez sur « Confirmer RDV »."));
        return false;
    }

    // État actuel dans la base
    const QList<QStringList> tous = afficher();
    if (tous.isEmpty() && !derniereErreur.isEmpty()) {
        QMessageBox::critical(page, "Base de données",
                              fr("Impossible de lire les rendez-vous :\n") + derniereErreur);
        return false;
    }
    QMap<int, QStringList> parId;
    QList<QStringList> confirmes;                    // rendez-vous déjà confirmés (pour détecter les conflits)
    for (const QStringList &l : tous) {
        parId[l[cId].toInt()] = l;
        if (estConfirme(l[cStatut]))
            confirmes << l;
    }

    // Vérifications avant confirmation
    const QDateTime maintenant = QDateTime::currentDateTime();
    QList<QStringList> aConfirmer;
    QStringList ignores;
    for (int id : ids) {
        const QString nom = fr("RDV ") + formaterId(id);
        if (!parId.contains(id)) {
            ignores << nom + fr(" : introuvable dans la base");
            continue;
        }
        const QStringList l = parId[id];
        if (estConfirme(l[cStatut])) {
            ignores << nom + fr(" : déjà confirmé");
            continue;
        }
        if (estAnnule(l[cStatut])) {
            ignores << nom + fr(" : rendez-vous annulé");
            continue;
        }
        if (debutDe(l).isValid() && debutDe(l) < maintenant) {
            ignores << nom + fr(" : la date et l'heure sont déjà passées");
            continue;
        }
        QString conflit;
        for (const QStringList &c : confirmes) {
            if (enConflit(l, c)) {
                conflit = nom + fr(" : en conflit avec le RDV ") + formaterId(c[cId].toInt())
                          + fr(" déjà confirmé (") + raisonsConflit(l, c).join(", ") + ")";
                break;
            }
        }
        if (!conflit.isEmpty()) {
            ignores << conflit;
            continue;
        }
        aConfirmer << l;
        confirmes << l;      // pour détecter un conflit entre deux rendez-vous confirmés en même temps
    }

    if (aConfirmer.isEmpty()) {
        QMessageBox::warning(page, "Confirmer RDV",
                             fr("Aucun rendez-vous à confirmer :\n\n• ") + ignores.join("\n• ")
                                 + fr("\n\nAstuce : le « Calendrier intelligent » propose un créneau libre."));
        return false;
    }

    // Demande de confirmation
    QString question;
    if (aConfirmer.size() == 1) {
        const QStringList &l = aConfirmer.first();
        question = fr("Confirmer le rendez-vous %1 ?\n\n%2 le %3 à %4 (%5 min)\nAnimal : %6\nEmployé : %7\nSalle : %8")
                       .arg(formaterId(l[cId].toInt()), l[cType], l[cDate], l[cHeure], l[cDuree],
                            l[cNomAnimal], l[cNomEmploye], l[cSalle]);
    } else {
        question = fr("Confirmer %1 rendez-vous ?").arg(aConfirmer.size());
    }
    if (!ignores.isEmpty())
        question += fr("\n\nIgnorés :\n• ") + ignores.join("\n• ");

    if (QMessageBox::question(page, "Confirmer RDV", question) != QMessageBox::Yes)
        return false;

    // Mise à jour dans la base
    int reussis = 0;
    QStringList erreurs;
    for (const QStringList &l : aConfirmer) {
        RendezVous rdv;
        rdv.setId(l[cId].toInt());
        if (rdv.confirmer())
            ++reussis;
        else
            erreurs << fr("RDV ") + formaterId(l[cId].toInt()) + " : " + derniereErreur;
    }

    colorerStatuts(table);

    if (!erreurs.isEmpty()) {
        QMessageBox::critical(page, fr("Base de données"),
                              fr("%1 rendez-vous confirmé(s). Erreurs :\n\n• ").arg(reussis) + erreurs.join("\n• "));
    } else {
        QMessageBox::information(page, "Confirmer RDV",
                                 reussis == 1 ? fr("Le rendez-vous a été confirmé.")
                                              : fr("%1 rendez-vous ont été confirmés.").arg(reussis));
    }
    return reussis > 0;
}

// ===========================================================================
//         9. CALENDRIER INTELLIGENT (bouton « Calendrier intelligent »)
// ===========================================================================

// Premiers créneaux libres (non chevauchants) de CE rendez-vous, à partir d'un jour donné
QList<QDateTime> RendezVous::creneauxLibres(const QDate &depuis, int max) const
{
    QList<QDateTime> resultat;
    const int     dureeMin      = duree;                    // on utilise les attributs de l'objet
    const int     exclureId     = id;                       // le rendez-vous ne bloque pas lui-même
    const int     niveau        = niveauPriorite(priorite);
    const QString salleCherchee = salle.trimmed();
    if (dureeMin <= 0 || max <= 0 || (salleCherchee.isEmpty() && idEmploye <= 0))
        return resultat;

    // Rendez-vous qui bloquent : même salle, même employé ou même animal
    QList<QPair<QDateTime, QDateTime>> occupes;
    for (const QStringList &l : afficher()) {
        if (l[cId].toInt() == exclureId || estAnnule(l[cStatut]))
            continue;
        const bool bloque = (!salleCherchee.isEmpty() && l[cSalle].trimmed() == salleCherchee)
                            || (idEmploye > 0 && l[cIdEmploye].toInt() == idEmploye)
                            || (idAnimal > 0 && l[cIdAnimal].toInt() == idAnimal);
        if (bloque && debutDe(l).isValid())
            occupes.append({ debutDe(l), finDe(l) });
    }

    // Selon la priorité : urgent = créneaux toutes les 5 min sur 7 jours au plus ;
    // très urgent = en plus, la pause de 12:00 à 13:00 est autorisée (urgence médicale).
    const int  pas      = niveau >= 1 ? 5 : PAS_MINUTES;
    const int  horizon  = niveau >= 1 ? qMin(JOURS_RECHERCHE, 7) : JOURS_RECHERCHE;
    const bool pauseOk  = niveau >= 2;

    const QDateTime maintenant = QDateTime::currentDateTime();
    for (int j = 0; j <= horizon && resultat.size() < max; ++j) {
        const QDate jour = depuis.addDays(j);
        if (jour.dayOfWeek() == Qt::Sunday)
            continue;

        const QDateTime fermeture(jour, HEURE_FERMETURE);
        const QDateTime pauseDebut(jour, PAUSE_DEBUT), pauseFin(jour, PAUSE_FIN);

        QDateTime debut(jour, HEURE_OUVERTURE);
        while (resultat.size() < max) {
            const QDateTime fin = debut.addSecs(dureeMin * 60);
            if (fin > fermeture)
                break;

            bool libre = debut >= maintenant && (pauseOk || !chevauche(debut, fin, pauseDebut, pauseFin));
            for (int k = 0; libre && k < occupes.size(); ++k)
                if (chevauche(debut, fin, occupes[k].first, occupes[k].second))
                    libre = false;

            if (libre) {
                resultat << debut;
                debut = fin;                                  // la proposition suivante ne chevauche pas celle-ci
            } else {
                debut = debut.addSecs(pas * 60);
            }
        }
    }
    return resultat;
}

// Créneaux selon la priorité. Très urgent sans employé choisi : on essaie tous les employés
// et on garde les créneaux les plus proches (le premier de la liste est le plus tôt possible).
QList<QPair<QDateTime, int>> RendezVous::proposerCreneaux(const QDate &depuis, int max) const
{
    QList<QPair<QDateTime, int>> resultat;
    if (niveauPriorite(priorite) >= 2 && idEmploye <= 0) {
        for (const auto &e : listerEmployes()) {
            RendezVous essai(*this);                  // même rendez-vous, avec cet employé
            essai.setIdEmploye(e.first);
            for (const QDateTime &d : essai.creneauxLibres(depuis, 1))
                resultat.append({ d, e.first });
        }
        std::sort(resultat.begin(), resultat.end(),
                  [](const QPair<QDateTime, int> &a, const QPair<QDateTime, int> &b) { return a.first < b.first; });
        while (resultat.size() > max)
            resultat.removeLast();
        return resultat;
    }
    for (const QDateTime &d : creneauxLibres(depuis, max))
        resultat.append({ d, idEmploye });
    return resultat;
}

namespace {

// Bouton « Résoudre ce conflit » : propose des solutions pour déplacer l'un des deux rendez-vous
// (autre employé, autre salle ou autre créneau libre), puis l'applique après accord.
// Retourne true si un rendez-vous a été modifié.
bool resoudreConflit(QWidget *parent, const QList<QStringList> &rdvs, int idA, int idB)
{
    auto cherche = [&](int id) -> QStringList {
        for (const QStringList &l : rdvs)
            if (l[cId].toInt() == id) return l;
        return QStringList();
    };
    const QStringList a = cherche(idA), b = cherche(idB);
    if (a.isEmpty() || b.isEmpty())
        return false;

    // On déplace celui qui est le moins « important » : non confirmé, moins prioritaire, plus récent
    auto score = [](const QStringList &l) {
        return (RendezVous::estConfirme(l[cStatut]) ? 10 : 0) + RendezVous::niveauPriorite(l[cPriorite]);
    };
    QStringList fixe = a, mobile = b;
    if (score(b) > score(a) || (score(b) == score(a) && b[cId].toInt() < a[cId].toInt()))
        std::swap(fixe, mobile);

    const int idM = mobile[cId].toInt();
    const QDateTime debut = debutDe(mobile), fin = finDe(mobile);

    // Une proposition est valable si elle n'est en conflit avec aucun autre rendez-vous
    auto libre = [&](const QStringList &cand) {
        for (const QStringList &l : rdvs)
            if (enConflit(cand, l)) return false;
        return true;
    };

    QStringList libelles;
    QList<QStringList> versions;
    auto ajouter = [&](const QString &libelle, const QStringList &cand) {
        libelles << libelle;
        versions << cand;
    };

    const QList<QPair<int, QString>> employes = RendezVous::listerEmployes();
    const QStringList salles = RendezVous::listerSalles();

    // 1) Même horaire (seulement s'il est dans le futur et dans les horaires de la clinique)
    if (debut >= QDateTime::currentDateTime() && dansHoraires(debut, fin, false)) {
        int n = 0;
        for (const auto &e : employes) {                       // autre employé, même salle
            if (QString::number(e.first) == mobile[cIdEmploye] || n >= 2) continue;
            QStringList cand = mobile;
            cand[cIdEmploye] = QString::number(e.first);
            cand[cNomEmploye] = e.second;
            if (libre(cand)) { ajouter(fr("Même horaire, avec l'employé ") + e.second, cand); ++n; }
        }
        n = 0;
        for (const QString &sl : salles) {                     // autre salle, même employé
            if (sl.trimmed() == mobile[cSalle].trimmed() || n >= 2) continue;
            QStringList cand = mobile;
            cand[cSalle] = sl.trimmed();
            if (libre(cand)) { ajouter(fr("Même horaire, dans la salle ") + sl.trimmed(), cand); ++n; }
        }
        if (versions.isEmpty()) {                              // autre employé ET autre salle
            for (const auto &e : employes) {
                for (const QString &sl : salles) {
                    if (!versions.isEmpty()) break;
                    QStringList cand = mobile;
                    cand[cIdEmploye] = QString::number(e.first);
                    cand[cNomEmploye] = e.second;
                    cand[cSalle] = sl.trimmed();
                    if (libre(cand))
                        ajouter(fr("Même horaire, employé %1 et salle %2").arg(e.second, sl.trimmed()), cand);
                }
            }
        }
    }

    // 2) Autre créneau libre (même employé, même salle, même animal ; la priorité est respectée)
    const QDate depuis = qMax(debut.date(), QDate::currentDate());
    const QList<QDateTime> libres = rdvDe(mobile).creneauxLibres(depuis, 3);
    for (const QDateTime &d : libres) {
        QStringList cand = mobile;
        cand[cDate]  = d.date().toString("dd/MM/yyyy");
        cand[cHeure] = d.time().toString("HH:mm");
        ajouter(fr("Nouveau créneau le %1 à %2 (même employé, même salle)")
                    .arg(cand[cDate], cand[cHeure]), cand);
    }

    const QString nomMobile = fr("RDV ") + formaterId(idM);
    if (versions.isEmpty()) {
        QMessageBox::information(parent, fr("Résoudre ce conflit"),
                                 fr("Aucune solution automatique n'a été trouvée pour le %1.\n"
                                    "Modifiez-le à la main dans le formulaire.").arg(nomMobile));
        return false;
    }

    bool ok = false;
    const QString choix = QInputDialog::getItem(
        parent, fr("Résoudre ce conflit"),
        fr("Conflit entre le RDV %1 et le RDV %2.\nLe %3 sera déplacé (%4, %5).\n\nChoisissez une solution :")
            .arg(formaterId(fixe[cId].toInt()), formaterId(idM), nomMobile, mobile[cType],
                 mobile[cStatut].isEmpty() ? fr("en attente") : mobile[cStatut]),
        libelles, 0, false, &ok);
    if (!ok)
        return false;
    const int k = libelles.indexOf(choix);
    if (k < 0)
        return false;
    const QStringList &nouv = versions[k];

    // Même règle que « Modifier » : l'e-mail du propriétaire de l'animal doit être vérifié
    const RendezVous rdv = rdvDe(nouv);
    if (!rdv.verifierEmail(parent, fr("Résolution d'un conflit (modification d'un rendez-vous)")))
        return false;

    if (!rdv.modifier()) {
        QMessageBox::critical(parent, fr("Base de données"),
                              fr("La modification a échoué :\n") + RendezVous::getDerniereErreur());
        return false;
    }
    QMessageBox::information(parent, fr("Résoudre ce conflit"),
                             fr("Le %1 a été déplacé : %2.").arg(nomMobile, choix.left(1).toLower() + choix.mid(1)));
    return true;
}

} // namespace

void RendezVous::calendrierIntelligent(QWidget *page)
{
    // Champs du formulaire de la page (facultatifs) : le créneau choisi pourra y être copié
    auto *dateForm   = page ? page->findChild<QDateEdit *>("dateEditRdv") : nullptr;
    auto *heureForm  = page ? page->findChild<QTimeEdit *>("timeEditRdv") : nullptr;
    auto *dureeForm  = page ? page->findChild<QSpinBox *>("spinBoxDureeRdv") : nullptr;
    auto *salleForm  = page ? page->findChild<QLineEdit *>("lineEditSalleRdv") : nullptr;
    auto *employeForm = page ? page->findChild<QComboBox *>("comboBoxEmployeRdv") : nullptr;

    QList<QStringList> rdvs = afficher();
    if (rdvs.isEmpty() && !derniereErreur.isEmpty()) {
        QMessageBox::critical(page, "Base de données",
                              fr("Impossible de lire les rendez-vous :\n") + derniereErreur);
        return;
    }

    const QLocale loc(QLocale::French);

    QDialog dlg(page);
    dlg.setWindowTitle(fr("Calendrier intelligent - Rendez-vous"));
    dlg.resize(1150, 820);
    dlg.setStyleSheet("QDialog { background:#F4F7F6; }"
                      "QGroupBox { font-weight:bold; color:#1B5E4B; border:1px solid #CBD5D3;"
                      " border-radius:8px; margin-top:12px; padding:12px 8px 8px 8px; background:white; }"
                      "QGroupBox::title { subcontrol-origin: margin; left:12px; padding:0 4px; }");

    auto *racine = new QVBoxLayout(&dlg);
    racine->setContentsMargins(16, 14, 16, 12);
    racine->setSpacing(10);

    auto *titre = new QLabel(fr("Calendrier intelligent"), &dlg);
    titre->setStyleSheet("font-size:16pt; font-weight:bold; color:#1B5E4B;");
    racine->addWidget(titre);

    auto *haut = new QHBoxLayout;
    haut->setSpacing(14);
    racine->addLayout(haut, 1);

    // ----- Colonne de gauche : calendrier + conflits -----
    auto *gauche = new QVBoxLayout;
    auto *cal = new QCalendarWidget(&dlg);
    cal->setLocale(loc);
    cal->setFirstDayOfWeek(Qt::Monday);
    cal->setGridVisible(true);
    cal->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    cal->setMinimumWidth(440);
    gauche->addWidget(cal);

    auto *legende = new QLabel(fr("<span style='color:#2E9E7A;'>■</span> jour avec rendez-vous &nbsp;&nbsp;"
                                  "<span style='color:#D9534F;'>■</span> jour avec conflit"), &dlg);
    legende->setStyleSheet("color:#6B7A78; font-size:9pt;");
    gauche->addWidget(legende);

    auto *labelConflits = new QLabel(&dlg);
    labelConflits->setWordWrap(true);
    labelConflits->setTextFormat(Qt::PlainText);
    labelConflits->setStyleSheet("background:white; border:1px solid #CBD5D3; border-radius:8px; padding:8px;");
    gauche->addWidget(labelConflits);

    // Résolution d'un conflit : on choisit le conflit dans la liste puis on clique sur le bouton
    auto *comboConflits = new QComboBox(&dlg);
    auto *btnResoudre = new QPushButton(fr("Résoudre ce conflit"), &dlg);
    btnResoudre->setCursor(Qt::PointingHandCursor);
    btnResoudre->setMinimumHeight(34);
    btnResoudre->setStyleSheet("QPushButton { background:#F28C28; color:white; border:none; border-radius:6px; padding:0 14px; font-weight:bold; }"
                               "QPushButton:hover { background:#E07B16; }");
    gauche->addWidget(comboConflits);
    gauche->addWidget(btnResoudre);
    QList<QPair<int, int>> paires;               // (ID_RDV, ID_RDV) de chaque conflit de la liste
    gauche->addStretch(1);
    haut->addLayout(gauche, 0);

    // ----- Colonne de droite : planning du jour -----
    auto *droite = new QVBoxLayout;
    auto *titreJour = new QLabel(&dlg);
    titreJour->setStyleSheet("font-size:12pt; font-weight:bold; color:#1F2A37;");
    droite->addWidget(titreJour);

    auto *planning = new QTableWidget(0, 7, &dlg);
    planning->setHorizontalHeaderLabels({ "Heure", "Type", fr("Priorité"), "Animal", fr("Employé"), "Salle", "Statut" });
    planning->setEditTriggers(QAbstractItemView::NoEditTriggers);
    planning->setSelectionBehavior(QAbstractItemView::SelectRows);
    planning->setSelectionMode(QAbstractItemView::SingleSelection);
    planning->verticalHeader()->setVisible(false);
    planning->horizontalHeader()->setStretchLastSection(true);
    planning->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    planning->setColumnWidth(0, 120);
    planning->setColumnWidth(2, 90);
    planning->setColumnWidth(3, 100);
    planning->setColumnWidth(4, 130);
    planning->setColumnWidth(5, 55);
    planning->setStyleSheet("QTableWidget { background:white; border:1px solid #CBD5D3; border-radius:8px; gridline-color:#E3EAE9; }"
                            "QHeaderView::section { background:#0F766E; color:white; font-weight:bold; border:none; padding:6px; }");
    droite->addWidget(planning, 1);

    auto *legendeJour = new QLabel(fr("<span style='color:#2E9E7A;'>■</span> confirmé &nbsp;&nbsp;"
                                      "<span style='color:#D9534F;'>■</span> en conflit (même salle, employé ou animal) &nbsp;&nbsp;"
                                      "<span style='color:#C0392B;'>Priorité en rouge</span> = urgent"), &dlg);
    legendeJour->setStyleSheet("color:#6B7A78; font-size:9pt;");
    droite->addWidget(legendeJour);
    haut->addLayout(droite, 1);

    // ----- Suggestion de créneau libre -----
    auto *groupe = new QGroupBox(fr("Suggestion de créneau libre"), &dlg);
    auto *g = new QGridLayout(groupe);
    g->setHorizontalSpacing(10);

    auto *spinDuree = new QSpinBox(groupe);
    spinDuree->setRange(5, 480);
    spinDuree->setSingleStep(5);
    spinDuree->setSuffix(" min");
    spinDuree->setValue(dureeForm && dureeForm->value() > 0 ? dureeForm->value() : 30);

    auto *editSalle = new QLineEdit(groupe);
    editSalle->setValidator(new QIntValidator(1, 999, editSalle));
    editSalle->setPlaceholderText("ex. 1");
    if (salleForm) editSalle->setText(salleForm->text());

    auto *comboEmploye = new QComboBox(groupe);
    comboEmploye->addItem(fr("— Tous —"), QVariant());
    for (const auto &e : listerEmployes())
        comboEmploye->addItem(e.second, e.first);
    if (employeForm && employeForm->currentData().isValid()) {
        const int i = comboEmploye->findData(employeForm->currentData());
        if (i >= 0) comboEmploye->setCurrentIndex(i);
    }

    // Priorité : un RDV urgent reçoit le premier créneau libre (très urgent : tous employés, pause comprise)
    auto *comboPriorite = new QComboBox(groupe);
    comboPriorite->addItem("Normal", 0);
    comboPriorite->addItem("Urgent", 1);
    comboPriorite->addItem(fr("Très urgent"), 2);
    auto *prioriteForm = page ? page->findChild<QComboBox *>("comboBoxPrioriteRdv") : nullptr;
    if (prioriteForm)
        comboPriorite->setCurrentIndex(qBound(0, niveauPriorite(prioriteForm->currentText()), 2));
    auto *infoPriorite = new QLabel(groupe);
    infoPriorite->setWordWrap(true);
    infoPriorite->setStyleSheet("color:#6B7A78; font-size:9pt;");
    auto majInfoPriorite = [=]() {
        const int n = comboPriorite->currentData().toInt();
        infoPriorite->setText(n == 2 ? fr("Très urgent : le créneau le plus proche, tous employés (si « — Tous — »), pause de midi comprise.")
                              : n == 1 ? fr("Urgent : le premier créneau libre, par pas de 5 min, sur 7 jours.")
                                       : fr("Normal : créneaux par pas de 15 min, sur 30 jours."));
    };
    QObject::connect(comboPriorite, QOverload<int>::of(&QComboBox::currentIndexChanged), groupe, majInfoPriorite);
    majInfoPriorite();

    auto *btnTrouver = new QPushButton(fr("Trouver des créneaux libres"), groupe);
    auto *comboCreneaux = new QComboBox(groupe);
    comboCreneaux->setMinimumWidth(260);
    auto *btnUtiliser = new QPushButton(fr("Utiliser ce créneau"), groupe);
    btnUtiliser->setEnabled(false);
    auto *infoSuggestion = new QLabel(
        fr("Horaires pris en compte : %1–%2, pause %3–%4, hors dimanche. Indiquez une salle et/ou un employé.")
            .arg(HEURE_OUVERTURE.toString("HH:mm"), HEURE_FERMETURE.toString("HH:mm"),
                 PAUSE_DEBUT.toString("HH:mm"), PAUSE_FIN.toString("HH:mm")), groupe);
    infoSuggestion->setStyleSheet("color:#6B7A78; font-size:9pt;");
    infoSuggestion->setWordWrap(true);

    for (QPushButton *b : { btnTrouver, btnUtiliser }) {
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(34);
    }
    btnTrouver->setStyleSheet("QPushButton { background:#0F766E; color:white; border:none; border-radius:6px; padding:0 14px; font-weight:bold; }"
                              "QPushButton:hover { background:#0C5F58; }");
    btnUtiliser->setStyleSheet("QPushButton { background:#F28C28; color:white; border:none; border-radius:6px; padding:0 14px; font-weight:bold; }"
                               "QPushButton:hover { background:#E07B16; } QPushButton:disabled { background:#D1D5DB; }");

    g->addWidget(new QLabel(fr("Durée"), groupe),   0, 0);
    g->addWidget(spinDuree,                          0, 1);
    g->addWidget(new QLabel("Salle", groupe),        0, 2);
    g->addWidget(editSalle,                          0, 3);
    g->addWidget(new QLabel(fr("Employé"), groupe),  0, 4);
    g->addWidget(comboEmploye,                       0, 5);
    g->addWidget(btnTrouver,                         0, 6);
    g->addWidget(new QLabel(fr("Priorité"), groupe), 1, 0);
    g->addWidget(comboPriorite,                      1, 1);
    g->addWidget(infoPriorite,                       1, 2, 1, 5);
    g->addWidget(new QLabel(fr("Créneaux proposés"), groupe), 2, 0, 1, 2);
    g->addWidget(comboCreneaux,                      2, 2, 1, 4);
    g->addWidget(btnUtiliser,                        2, 6);
    g->addWidget(infoSuggestion,                     3, 0, 1, 7);
    g->setColumnStretch(5, 1);
    racine->addWidget(groupe);

    auto *fermer = new QPushButton("Fermer", &dlg);
    fermer->setCursor(Qt::PointingHandCursor);
    fermer->setMinimumHeight(36);
    fermer->setStyleSheet("QPushButton { background:#6B7A78; color:white; border:none; border-radius:6px; padding:0 22px; font-weight:bold; }"
                          "QPushButton:hover { background:#55635F; }");
    QObject::connect(fermer, &QPushButton::clicked, &dlg, &QDialog::reject);
    auto *bas = new QHBoxLayout;
    bas->addStretch();
    bas->addWidget(fermer);
    racine->addLayout(bas);

    // ----- Calendrier : jours avec rendez-vous (vert) et jours avec conflit (rouge) + liste des conflits -----
    auto colorerCalendrier = [&]() {
        cal->setDateTextFormat(QDate(), QTextCharFormat());          // efface tous les formats
        QSet<QDate> jours, joursConflit;
        QStringList lignesConflit;
        paires.clear();
        comboConflits->clear();
        for (int i = 0; i < rdvs.size(); ++i) {
            const QDate d = QDate::fromString(rdvs[i][cDate], "dd/MM/yyyy");
            if (d.isValid() && !estAnnule(rdvs[i][cStatut])) jours.insert(d);
            for (int j = i + 1; j < rdvs.size(); ++j) {
                if (!enConflit(rdvs[i], rdvs[j]))
                    continue;
                joursConflit.insert(d);
                const QString ligne = QString("%1 %2 : RDV %3 / RDV %4 (%5)")
                                          .arg(rdvs[i][cDate], rdvs[i][cHeure],
                                               formaterId(rdvs[i][cId].toInt()), formaterId(rdvs[j][cId].toInt()),
                                               raisonsConflit(rdvs[i], rdvs[j]).join(", "));
                lignesConflit << "• " + ligne;
                comboConflits->addItem(ligne);
                paires.append({ rdvs[i][cId].toInt(), rdvs[j][cId].toInt() });
            }
        }
        for (const QDate &d : jours) {
            QTextCharFormat f;
            f.setFontWeight(QFont::Bold);
            f.setBackground(joursConflit.contains(d) ? QColor("#F9D3CE") : QColor("#CDEAE6"));
            cal->setDateTextFormat(d, f);
        }
        comboConflits->setVisible(!paires.isEmpty());
        btnResoudre->setVisible(!paires.isEmpty());
        if (lignesConflit.isEmpty()) {
            labelConflits->setText(fr("✔ Aucun conflit détecté entre les rendez-vous."));
            labelConflits->setStyleSheet("background:#E8F6EE; border:1px solid #B7E1C6; border-radius:8px; padding:8px; color:#1B5E4B;");
        } else {
            const int n = lignesConflit.size();
            if (n > 5) { lignesConflit = lignesConflit.mid(0, 5); lignesConflit << fr("… et %1 autre(s)").arg(n - 5); }
            labelConflits->setText(fr("⚠ %1 conflit(s) détecté(s) :\n").arg(n) + lignesConflit.join("\n"));
            labelConflits->setStyleSheet("background:#FDECEA; border:1px solid #F1B8B1; border-radius:8px; padding:8px; color:#8E2A20;");
        }
    };

    // ----- Planning du jour sélectionné -----
    auto afficherJour = [&]() {
        const QDate jour = cal->selectedDate();
        QList<QStringList> duJour;
        for (const QStringList &l : rdvs)
            if (QDate::fromString(l[cDate], "dd/MM/yyyy") == jour)
                duJour << l;
        std::sort(duJour.begin(), duJour.end(),
                  [](const QStringList &a, const QStringList &b) { return a[cHeure] < b[cHeure]; });

        titreJour->setText(loc.toString(jour, "dddd d MMMM yyyy") + QString("  -  %1 rendez-vous").arg(duJour.size()));
        planning->setRowCount(0);
        for (const QStringList &l : duJour) {
            bool conflit = false;
            for (const QStringList &m : rdvs)
                if (enConflit(l, m)) { conflit = true; break; }

            const QStringList cellules = {
                l[cHeure] + " - " + finDe(l).time().toString("HH:mm"),
                l[cType], l[cPriorite], l[cNomAnimal], l[cNomEmploye], l[cSalle],
                l[cStatut].isEmpty() ? fr("en attente") : l[cStatut]
            };
            const int row = planning->rowCount();
            planning->insertRow(row);
            for (int c = 0; c < cellules.size(); ++c) {
                auto *it = new QTableWidgetItem(cellules[c]);
                it->setTextAlignment(Qt::AlignCenter);
                if (conflit)
                    it->setBackground(QColor("#FBE0DC"));
                else if (estConfirme(l[cStatut]))
                    it->setBackground(QColor("#DDF3E4"));
                if (c == 2 && estUrgent(l[cPriorite])) {
                    it->setForeground(QColor("#C0392B"));
                    QFont f = it->font(); f.setBold(true); it->setFont(f);
                }
                planning->setItem(row, c, it);
            }
        }
    };

    QObject::connect(cal, &QCalendarWidget::selectionChanged, &dlg, afficherJour);

    // ----- Recherche de créneaux libres -----
    auto trouver = [&]() {
        const int idEmp = comboEmploye->currentData().isValid() ? comboEmploye->currentData().toInt() : 0;
        const QString salle = editSalle->text().trimmed();
        const int niveau = comboPriorite->currentData().toInt();
        // Très urgent sans employé : tous les employés sont essayés, une salle n'est pas obligatoire
        if (salle.isEmpty() && idEmp <= 0 && niveau < 2) {
            QMessageBox::information(&dlg, fr("Calendrier intelligent"),
                                     fr("Indiquez une salle et/ou choisissez un employé pour chercher un créneau libre."));
            return;
        }
        const QDate depuis = qMax(cal->selectedDate(), QDate::currentDate());
        RendezVous modele;                              // rendez-vous décrit par les champs de la fenêtre
        modele.setDuree(spinDuree->value());
        modele.setSalle(salle);
        modele.setIdEmploye(idEmp);
        modele.setPriorite(comboPriorite->currentText());
        const QList<QPair<QDateTime, int>> libres = modele.proposerCreneaux(depuis);

        comboCreneaux->clear();
        for (int i = 0; i < libres.size(); ++i) {
            const QDateTime &d = libres[i].first;
            QString texte = loc.toString(d, "ddd d MMM yyyy") + fr(" à ") + d.time().toString("HH:mm");
            if (idEmp <= 0 && libres[i].second > 0) {                     // employé trouvé automatiquement
                const int ie = comboEmploye->findData(libres[i].second);
                if (ie >= 0) texte += " - " + comboEmploye->itemText(ie);
            }
            if (niveau > 0 && i == 0)
                texte += fr("  (le plus tôt)");
            comboCreneaux->addItem(texte, d);
            comboCreneaux->setItemData(i, libres[i].second, Qt::UserRole + 1);
        }
        btnUtiliser->setEnabled(!libres.isEmpty());
        if (libres.isEmpty())
            QMessageBox::information(&dlg, fr("Calendrier intelligent"),
                                     fr("Aucun créneau libre trouvé pour ces critères (%1 jours).")
                                         .arg(niveau > 0 ? 7 : 30));
    };
    QObject::connect(btnTrouver, &QPushButton::clicked, &dlg, trouver);

    // Choisir une proposition affiche le planning de ce jour
    QObject::connect(comboCreneaux, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int i) {
        if (i >= 0) cal->setSelectedDate(comboCreneaux->itemData(i).toDateTime().date());
    });

    // « Utiliser ce créneau » : copie la date, l'heure, la durée (et la salle / l'employé) dans le formulaire
    QObject::connect(btnUtiliser, &QPushButton::clicked, &dlg, [&]() {
        const QDateTime d = comboCreneaux->currentData().toDateTime();
        if (!d.isValid())
            return;
        if (dateForm) {
            if (d.date() < dateForm->minimumDate()) dateForm->setMinimumDate(d.date());
            dateForm->setDate(d.date());
        }
        if (heureForm) heureForm->setTime(d.time());
        if (dureeForm) dureeForm->setValue(spinDuree->value());
        if (salleForm && !editSalle->text().trimmed().isEmpty())
            salleForm->setText(editSalle->text().trimmed());
        int idEmpChoisi = comboCreneaux->currentData(Qt::UserRole + 1).toInt();   // employé du créneau
        if (idEmpChoisi <= 0 && comboEmploye->currentData().isValid())
            idEmpChoisi = comboEmploye->currentData().toInt();
        if (employeForm && idEmpChoisi > 0) {
            const int i = employeForm->findData(idEmpChoisi);
            if (i >= 0) employeForm->setCurrentIndex(i);
        }
        if (prioriteForm) {                                    // la priorité choisie est copiée aussi
            for (int i = 0; i < prioriteForm->count(); ++i)
                if (niveauPriorite(prioriteForm->itemText(i)) == comboPriorite->currentData().toInt()) {
                    prioriteForm->setCurrentIndex(i);
                    break;
                }
        }
        dlg.accept();
        QMessageBox::information(page, fr("Calendrier intelligent"),
                                 fr("Le créneau du %1 à %2 a été copié dans le formulaire.\n"
                                    "Choisissez l'animal puis cliquez sur « Enregistrer ».")
                                     .arg(d.date().toString("dd/MM/yyyy"), d.time().toString("HH:mm")));
    });

    // « Résoudre ce conflit » : après modification, on relit la base et on réaffiche tout
    QObject::connect(btnResoudre, &QPushButton::clicked, &dlg, [&]() {
        const int k = comboConflits->currentIndex();
        if (k < 0 || k >= paires.size())
            return;
        if (resoudreConflit(&dlg, rdvs, paires[k].first, paires[k].second)) {
            rdvs = afficher();
            colorerCalendrier();
            afficherJour();
        }
    });

    // Premier affichage : jour du formulaire (ou aujourd'hui)
    colorerCalendrier();
    cal->setSelectedDate(dateForm && dateForm->date() >= QDate::currentDate() ? dateForm->date() : QDate::currentDate());
    afficherJour();

    dlg.exec();
}

// ===========================================================================
//   10. VÉRIFICATION DE L'E-MAIL PAR CODE (métier avancé)
//   Avant d'ajouter, modifier ou supprimer un rendez-vous, un code à 6 chiffres est envoyé
//   à l'adresse du champ « EMAIL » ; l'action n'a lieu que si le bon code est saisi.
//   Envoi en SMTP (Gmail) avec le module Qt « network » uniquement.
// ===========================================================================
namespace {

// ----- PARAMÈTRES DU COMPTE QUI ENVOIE LES CODES (à adapter ici, un seul endroit) -----
// Gmail : il faut un « mot de passe d'application » (16 caractères), PAS le mot de passe Gmail normal.
const char *SMTP_SERVEUR      = "smtp.gmail.com";
const int   SMTP_PORT         = 465;                           // 465 = SSL direct ; 587 = STARTTLS
const char *SMTP_UTILISATEUR  = "asmizeineb5@gmail.com";       // compte Gmail expéditeur
const char *SMTP_MOT_DE_PASSE = "veao lrey fwgs lcjy";         // <-- COLLEZ ICI le mot de passe d'application

enum class Securite { Ssl, StartTls, Aucune };                 // « Aucune » = tests locaux uniquement
const Securite SMTP_SECURITE  = Securite::Ssl;

const int DELAI_RESEAU_MS      = 15000;   // attente maximale d'une réponse du serveur
const int VALIDITE_CODE_SEC    = 300;     // un code est valable 5 minutes
const int PAUSE_RENVOI_SEC     = 30;      // délai avant de pouvoir redemander un code
const int ESSAIS_MAX           = 3;       // essais autorisés par code

// Lit une réponse SMTP (éventuellement sur plusieurs lignes « 250-... ») et vérifie son code
bool smtpLire(QSslSocket &sock, int attendu, QString &erreur)
{
    QByteArray derniere;
    for (;;) {
        while (!sock.canReadLine()) {
            if (!sock.waitForReadyRead(DELAI_RESEAU_MS)) {
                erreur = fr("Le serveur mail ne répond pas (délai dépassé). Vérifiez votre connexion Internet.");
                return false;
            }
        }
        derniere = sock.readLine().trimmed();
        if (derniere.size() < 4 || derniere.at(3) != '-')
            break;                                   // dernière ligne de la réponse
    }
    const int code = derniere.left(3).toInt();
    if (code != attendu) {
        if (code == 535 || code == 534)
            erreur = fr("Authentification refusée par Gmail : vérifiez l'adresse et le « mot de passe d'application » "
                        "(16 caractères) dans RendezVous.cpp.");
        else
            erreur = fr("Réponse inattendue du serveur mail : ") + QString::fromUtf8(derniere);
        return false;
    }
    return true;
}

bool smtpCommande(QSslSocket &sock, const QByteArray &ligne, int attendu, QString &erreur)
{
    sock.write(ligne + "\r\n");
    if (!sock.waitForBytesWritten(DELAI_RESEAU_MS)) {
        erreur = fr("Envoi impossible vers le serveur mail.");
        return false;
    }
    return smtpLire(sock, attendu, erreur);
}

bool smtpSslDisponible(QString &erreur)
{
    if (!QSslSocket::supportsSsl()) {
        erreur = fr("Le chiffrement SSL n'est pas disponible dans cette installation de Qt "
                    "(Qt 5 : copiez libssl / libcrypto d'OpenSSL à côté de l'exécutable).");
        return false;
    }
    return true;
}

bool smtpConnecter(QSslSocket &sock, QString &erreur)
{
    const QString hote = QString::fromUtf8(SMTP_SERVEUR);

    if (SMTP_SECURITE == Securite::Ssl) {
        if (!smtpSslDisponible(erreur)) return false;
        sock.connectToHostEncrypted(hote, SMTP_PORT);
        if (!sock.waitForEncrypted(DELAI_RESEAU_MS)) {
            erreur = fr("Connexion impossible à ") + hote + " : " + sock.errorString();
            return false;
        }
        return smtpLire(sock, 220, erreur) && smtpCommande(sock, "EHLO petnova.local", 250, erreur);
    }

    sock.connectToHost(hote, SMTP_PORT);
    if (!sock.waitForConnected(DELAI_RESEAU_MS)) {
        erreur = fr("Connexion impossible à ") + hote + " : " + sock.errorString();
        return false;
    }
    if (!smtpLire(sock, 220, erreur) || !smtpCommande(sock, "EHLO petnova.local", 250, erreur))
        return false;

    if (SMTP_SECURITE == Securite::StartTls) {
        if (!smtpSslDisponible(erreur) || !smtpCommande(sock, "STARTTLS", 220, erreur))
            return false;
        sock.startClientEncryption();
        if (!sock.waitForEncrypted(DELAI_RESEAU_MS)) {
            erreur = fr("Échec du chiffrement TLS : ") + sock.errorString();
            return false;
        }
        return smtpCommande(sock, "EHLO petnova.local", 250, erreur);
    }
    return true;
}

// Base64 coupé en lignes de 76 caractères (format MIME)
QByteArray base64Mime(const QByteArray &donnees)
{
    const QByteArray b64 = donnees.toBase64();
    QByteArray sortie;
    for (int i = 0; i < b64.size(); i += 76)
        sortie += b64.mid(i, 76) + "\r\n";
    return sortie;
}

// « zeineb@gmail.com » -> « z***@gmail.com »
QString masquer(const QString &email)
{
    const int arobase = email.indexOf('@');
    if (arobase <= 1)
        return email;
    return email.left(1) + "***" + email.mid(arobase);
}

QString genererCode()
{
    return QString("%1").arg(QRandomGenerator::securelySeeded().bounded(0, 1000000), 6, 10, QChar('0'));
}

QString mmss(int secondes)
{
    return QString("%1:%2").arg(secondes / 60, 2, 10, QChar('0')).arg(secondes % 60, 2, 10, QChar('0'));
}

} // namespace

// ==================== OUTILS E-MAIL ====================
bool RendezVous::emailValide(const QString &email)
{
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z0-9._%+\\-]+@[A-Za-z0-9\\-]+(\\.[A-Za-z0-9\\-]+)*\\.[A-Za-z]{2,}$"));
    return re.match(email.trimmed()).hasMatch();
}

// E-mail du propriétaire de l'animal du rendez-vous (table ANIMAL, colonne EMAIL_PROPRIETAIRE).
// Le nom exact de la colonne est cherché dans la base (au cas où il serait différent : EMAIL_PROP...).
QString RendezVous::emailProprietaire() const
{
    if (idAnimal <= 0)
        return QString();

    QSqlQuery cherche;
    QString colonne = "EMAIL_PROPRIETAIRE";
    if (cherche.exec("SELECT COLUMN_NAME FROM USER_TAB_COLUMNS WHERE TABLE_NAME = 'ANIMAL' "
                     "AND COLUMN_NAME LIKE 'EMAIL%' ORDER BY COLUMN_ID") && cherche.next())
        colonne = cherche.value(0).toString();            // nom lu dans la base : pas d'injection possible

    QSqlQuery query;
    query.prepare("SELECT " + colonne + " FROM ANIMAL WHERE ID_ANIMAL = :id");
    query.bindValue(":id", idAnimal);
    if (query.exec() && query.next())
        return query.value(0).toString().trimmed();
    derniereErreur = query.lastError().text();
    return QString();
}

// Envoi d'un e-mail simple (texte + HTML). En cas d'échec, derniereErreur contient la raison.
bool RendezVous::envoyerEmail(const QString &destinataire, const QString &sujet,
                              const QString &texte, const QString &html)
{
    const QString expediteur = QString::fromUtf8(SMTP_UTILISATEUR);
    QString motDePasse = QString::fromUtf8(SMTP_MOT_DE_PASSE);
    motDePasse.remove(' ');                       // Google affiche le mot de passe avec des espaces

    if (motDePasse.isEmpty() || motDePasse.startsWith("xxxx", Qt::CaseInsensitive)) {
        derniereErreur = fr("Le mot de passe d'application Gmail n'est pas encore configuré "
                    "(constante SMTP_MOT_DE_PASSE dans RendezVous.cpp).");
        return false;
    }

    QSslSocket sock;
    QString err;
    bool ok = smtpConnecter(sock, err)
              && smtpCommande(sock, "AUTH LOGIN", 334, err)
              && smtpCommande(sock, expediteur.toUtf8().toBase64(), 334, err)
              && smtpCommande(sock, motDePasse.toUtf8().toBase64(), 235, err)
              && smtpCommande(sock, "MAIL FROM:<" + expediteur.toUtf8() + ">", 250, err)
              && smtpCommande(sock, "RCPT TO:<" + destinataire.trimmed().toUtf8() + ">", 250, err)
              && smtpCommande(sock, "DATA", 354, err);

    if (ok) {
        const QByteArray frontiere = "=_petnova_" + QUuid::createUuid().toByteArray(QUuid::Id128);
        QByteArray msg;
        msg += "From: PetNova <" + expediteur.toUtf8() + ">\r\n";
        msg += "To: <" + destinataire.trimmed().toUtf8() + ">\r\n";
        msg += "Subject: =?UTF-8?B?" + sujet.toUtf8().toBase64() + "?=\r\n";
        msg += "Date: " + QLocale::c().toString(QDateTime::currentDateTimeUtc(), "ddd, dd MMM yyyy HH:mm:ss").toUtf8() + " +0000\r\n";
        msg += "Message-ID: <" + QUuid::createUuid().toByteArray(QUuid::Id128) + "@petnova.local>\r\n";
        msg += "MIME-Version: 1.0\r\n";
        msg += "Content-Type: multipart/alternative; boundary=\"" + frontiere + "\"\r\n\r\n";

        msg += "--" + frontiere + "\r\n";
        msg += "Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n";
        msg += base64Mime(texte.toUtf8());
        msg += "--" + frontiere + "\r\n";
        msg += "Content-Type: text/html; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n";
        msg += base64Mime(html.toUtf8());
        msg += "--" + frontiere + "--\r\n";
        msg += ".\r\n";                           // fin des données (le base64 ne contient jamais de ligne « . »)

        sock.write(msg);
        ok = sock.waitForBytesWritten(DELAI_RESEAU_MS) && smtpLire(sock, 250, err);
        if (!ok && err.isEmpty())
            err = fr("L'envoi du message a échoué.");
    }

    if (ok) {
        sock.write("QUIT\r\n");
        sock.waitForBytesWritten(2000);
        sock.disconnectFromHost();
        return true;
    }

    derniereErreur = err;
    return false;
}

// ==================== VÉRIFICATION PAR CODE (bouton Enregistrer / Supprimer) ====================
bool RendezVous::verifierEmail(QWidget *parent, const QString &action) const
{
    // L'e-mail et le détail viennent du rendez-vous lui-même (son animal, ses attributs)
    const QString email  = emailProprietaire().trimmed();
    const QString detail = decrire();

    if (!emailValide(email)) {
        QMessageBox::warning(parent, fr("Email du propriétaire"),
                             fr("%1 nécessite l'e-mail du propriétaire de l'animal, mais l'adresse "
                                "enregistrée dans la table ANIMAL est absente ou invalide%2.")
                                 .arg(action, email.isEmpty() ? QString() : " (« " + email + " »)"));
        return false;
    }

    // Envoie un nouveau code ; retourne false (et affiche l'erreur) si l'envoi échoue
    QString code;
    auto envoyerCode = [&]() -> bool {
        code = genererCode();

        const QString texte =
            fr("Bonjour,\n\nVotre code de vérification PetNova est : %1\n\n"
               "Action demandée : %2\n%3\n\n"
               "Ce code est valable %4 minutes. Si vous n'êtes pas à l'origine de cette demande, ignorez ce message.\n\n"
               "PetNova - Gestion des rendez-vous").arg(code, action, detail).arg(VALIDITE_CODE_SEC / 60);

        const QString html =
            fr("<div style='font-family:Segoe UI,Arial,sans-serif;max-width:460px;margin:auto;border:1px solid #CBD5D3;"
               "border-radius:12px;padding:24px;color:#1F2A37;'>"
               "<h2 style='color:#1B5E4B;margin-top:0;'>PetNova - Vérification de l'e-mail</h2>"
               "<p>Action demandée : <b>%1</b><br><span style='color:#6B7A78;'>%2</span></p>"
               "<p>Votre code de vérification :</p>"
               "<p style='font-size:32px;font-weight:bold;letter-spacing:8px;text-align:center;background:#E8F6EE;"
               "color:#0F766E;border-radius:8px;padding:12px;'>%3</p>"
               "<p style='color:#6B7A78;font-size:13px;'>Ce code est valable %4 minutes. "
               "Si vous n'êtes pas à l'origine de cette demande, ignorez ce message.</p></div>")
                .arg(action.toHtmlEscaped(), detail.toHtmlEscaped(), code).arg(VALIDITE_CODE_SEC / 60);

        QApplication::setOverrideCursor(Qt::WaitCursor);
        const bool ok = envoyerEmail(email, fr("PetNova - Code de vérification : ") + code, texte, html);
        QApplication::restoreOverrideCursor();

        if (!ok)
            QMessageBox::critical(parent, fr("Vérification de l'e-mail"),
                                  fr("Impossible d'envoyer le code à %1 :\n\n%2").arg(email, derniereErreur));
        return ok;
    };

    if (!envoyerCode())
        return false;

    // ----- Fenêtre de saisie du code -----
    QDialog dlg(parent);
    dlg.setWindowTitle(fr("Vérification de l'e-mail"));
    dlg.setModal(true);
    dlg.setMinimumWidth(430);
    dlg.setStyleSheet("QDialog { background:#F4F7F6; } QLabel { color:#1F2A37; }");

    auto *racine = new QVBoxLayout(&dlg);
    racine->setContentsMargins(20, 18, 20, 16);
    racine->setSpacing(10);

    auto *titre = new QLabel(fr("Vérification de l'e-mail"), &dlg);
    titre->setStyleSheet("font-size:15pt; font-weight:bold; color:#1B5E4B;");
    racine->addWidget(titre);

    auto *info = new QLabel(
        fr("Un code à 6 chiffres a été envoyé à <b>%1</b>.<br>"
           "Action : <b>%2</b><br><span style='color:#6B7A78;'>%3</span>")
            .arg(masquer(email).toHtmlEscaped(), action.toHtmlEscaped(), detail.toHtmlEscaped()), &dlg);
    info->setWordWrap(true);
    racine->addWidget(info);

    auto *champ = new QLineEdit(&dlg);
    champ->setMaxLength(6);
    champ->setAlignment(Qt::AlignCenter);
    champ->setPlaceholderText("000000");
    champ->setValidator(new QRegularExpressionValidator(QRegularExpression("\\d{0,6}"), champ));
    champ->setMinimumHeight(46);
    champ->setStyleSheet("QLineEdit { background:white; border:1px solid #CBD5D3; border-radius:8px;"
                         " font-size:20pt; letter-spacing:6px; font-weight:bold; }"
                         "QLineEdit:focus { border:2px solid #0F766E; }");
    racine->addWidget(champ);

    auto *statut = new QLabel(&dlg);
    statut->setWordWrap(true);
    statut->setStyleSheet("color:#6B7A78; font-size:9pt;");
    racine->addWidget(statut);

    auto *btnRenvoyer = new QPushButton(fr("Renvoyer le code"), &dlg);
    auto *btnVerifier = new QPushButton(fr("Vérifier"), &dlg);
    auto *btnAnnuler  = new QPushButton(fr("Annuler"), &dlg);
    for (QPushButton *b : { btnRenvoyer, btnVerifier, btnAnnuler }) {
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(36);
    }
    btnVerifier->setDefault(true);
    btnVerifier->setStyleSheet("QPushButton { background:#0F766E; color:white; border:none; border-radius:6px; padding:0 18px; font-weight:bold; }"
                               "QPushButton:hover { background:#0C5F58; } QPushButton:disabled { background:#D1D5DB; }");
    btnRenvoyer->setStyleSheet("QPushButton { background:#F28C28; color:white; border:none; border-radius:6px; padding:0 14px; font-weight:bold; }"
                               "QPushButton:hover { background:#E07B16; } QPushButton:disabled { background:#D1D5DB; }");
    btnAnnuler->setStyleSheet("QPushButton { background:#6B7A78; color:white; border:none; border-radius:6px; padding:0 18px; font-weight:bold; }"
                              "QPushButton:hover { background:#55635F; }");

    auto *bas = new QHBoxLayout;
    bas->addWidget(btnRenvoyer);
    bas->addStretch();
    bas->addWidget(btnAnnuler);
    bas->addWidget(btnVerifier);
    racine->addLayout(bas);

    // ----- État : expiration, essais, délai avant renvoi -----
    QDateTime expiration = QDateTime::currentDateTime().addSecs(VALIDITE_CODE_SEC);
    QDateTime renvoiPossible = QDateTime::currentDateTime().addSecs(PAUSE_RENVOI_SEC);
    int essais = ESSAIS_MAX;
    bool bloque = false;

    auto majAffichage = [&]() {
        const int restant = int(QDateTime::currentDateTime().secsTo(expiration));
        const int avantRenvoi = int(QDateTime::currentDateTime().secsTo(renvoiPossible));

        if (!bloque && restant <= 0) {
            bloque = true;
            champ->setEnabled(false);
            btnVerifier->setEnabled(false);
            statut->setText(fr("⌛ Le code a expiré. Cliquez sur « Renvoyer le code »."));
            statut->setStyleSheet("color:#C0392B; font-size:9pt; font-weight:bold;");
        } else if (!bloque) {
            statut->setText(fr("Code valable encore %1 - essais restants : %2").arg(mmss(restant)).arg(essais));
            statut->setStyleSheet("color:#6B7A78; font-size:9pt;");
        }
        btnRenvoyer->setEnabled(avantRenvoi <= 0);
        btnRenvoyer->setText(avantRenvoi > 0 ? fr("Renvoyer le code (%1 s)").arg(avantRenvoi) : fr("Renvoyer le code"));
    };

    auto *minuterie = new QTimer(&dlg);
    minuterie->setInterval(1000);
    QObject::connect(minuterie, &QTimer::timeout, &dlg, majAffichage);
    minuterie->start();
    majAffichage();

    QObject::connect(btnAnnuler, &QPushButton::clicked, &dlg, &QDialog::reject);

    QObject::connect(btnRenvoyer, &QPushButton::clicked, &dlg, [&]() {
        if (!envoyerCode())
            return;
        expiration = QDateTime::currentDateTime().addSecs(VALIDITE_CODE_SEC);
        renvoiPossible = QDateTime::currentDateTime().addSecs(PAUSE_RENVOI_SEC);
        essais = ESSAIS_MAX;
        bloque = false;
        champ->setEnabled(true);
        champ->clear();
        champ->setFocus();
        btnVerifier->setEnabled(true);
        majAffichage();
        QMessageBox::information(&dlg, fr("Vérification de l'e-mail"), fr("Un nouveau code a été envoyé."));
    });

    QObject::connect(btnVerifier, &QPushButton::clicked, &dlg, [&]() {
        const QString saisi = champ->text().trimmed();
        if (saisi.size() != 6) {
            QMessageBox::warning(&dlg, fr("Code incomplet"), fr("Saisissez les 6 chiffres reçus par e-mail."));
            champ->setFocus();
            return;
        }
        if (QDateTime::currentDateTime() >= expiration) {
            majAffichage();
            return;
        }
        if (saisi == code) {
            dlg.accept();                          // e-mail vérifié
            return;
        }
        --essais;
        champ->clear();
        if (essais <= 0) {
            QMessageBox::critical(&dlg, fr("Code incorrect"),
                                  fr("Trop de tentatives. L'opération est annulée : redemandez un code."));
            dlg.reject();
            return;
        }
        QMessageBox::warning(&dlg, fr("Code incorrect"),
                             fr("Le code saisi est incorrect. Il vous reste %1 essai(s).").arg(essais));
        champ->setFocus();
        majAffichage();
    });

    champ->setFocus();
    return dlg.exec() == QDialog::Accepted;
}
