#include "RendezVous.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

QString RendezVous::derniereErreur;

// ==================== CONSTRUCTEURS ====================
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

// ==================== AJOUTER ====================
bool RendezVous::ajouter() const
{
    QSqlQuery query;

    // HEURE_RDV est une colonne DATE : on y stocke la date + l'heure.
    // STATUT_RDV est obligatoire (NOT NULL) : « en attente » par défaut à l'ajout.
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
    query.bindValue(":statut", QString("en attente"));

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

// ==================== AFFICHER ====================
QList<QStringList> RendezVous::afficher()
{
    QList<QStringList> liste;
    QSqlQuery query;

    if (!query.exec("SELECT r.ID_RDV, r.PRIORITE, r.DUREE_RDV, r.TYPE_RDV, r.SALLE, "
                    "TO_CHAR(r.HEURE_RDV, 'HH24:MI'), r.DATE_RDV, a.NOM_ANIMAL, "
                    "r.ID_ANIMAL, r.ID_EMPLOYE, TRIM(e.NOM || ' ' || e.PRENOM) "
                    "FROM RENDEZ_VOUS r "
                    "LEFT JOIN ANIMAL a ON a.ID_ANIMAL = r.ID_ANIMAL "
                    "LEFT JOIN EMPLOYE e ON e.ID_EMPLOYE = r.ID_EMPLOYE "
                    "ORDER BY r.ID_RDV")) {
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
              << query.value(10).toString();             // nom de l'employé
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
    static const QStringList autorisees = { "TYPE_RDV", "PRIORITE", "SALLE" };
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