#ifndef RENDEZVOUS_H
#define RENDEZVOUS_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>
#include <QDate>
#include <QTime>

// Classe RendezVous : un objet = un rendez-vous (une ligne de la table Oracle RENDEZ_VOUS).
class RendezVous
{
private:
    // ----- Attributs -----
    int     id;          // ID_RDV
    QString priorite;    // PRIORITE
    int     duree;       // DUREE_RDV (minutes)
    QString type;        // TYPE_RDV
    QString salle;       // SALLE
    QTime   heure;       // HEURE_RDV
    QDate   date;        // DATE_RDV
    int     idAnimal;    // ID_ANIMAL  -> table ANIMAL
    int     idEmploye;   // ID_EMPLOYE -> table EMPLOYE

    static QString derniereErreur;   // dernier message d'erreur SQL

public:
    // ----- Constructeurs -----
    RendezVous();
    RendezVous(int id, const QString &priorite, int duree, const QString &type,
               const QString &salle, const QTime &heure, const QDate &date,
               int idAnimal, int idEmploye);

    // ----- Accesseurs (getters) -----
    int     getId() const        { return id; }
    QString getPriorite() const  { return priorite; }
    int     getDuree() const     { return duree; }
    QString getType() const      { return type; }
    QString getSalle() const     { return salle; }
    QTime   getHeure() const     { return heure; }
    QDate   getDate() const      { return date; }
    int     getIdAnimal() const  { return idAnimal; }
    int     getIdEmploye() const { return idEmploye; }

    // ----- Mutateurs (setters) -----
    void setId(int v)                    { id = v; }
    void setPriorite(const QString &v)   { priorite = v; }
    void setDuree(int v)                 { duree = v; }
    void setType(const QString &v)       { type = v; }
    void setSalle(const QString &v)      { salle = v; }
    void setHeure(const QTime &v)        { heure = v; }
    void setDate(const QDate &v)         { date = v; }
    void setIdAnimal(int v)              { idAnimal = v; }
    void setIdEmploye(int v)             { idEmploye = v; }

    // ----- CRUD (agissent sur l'objet courant) -----
    bool ajouter() const;      // INSERT
    bool modifier() const;     // UPDATE du rendez-vous d'identifiant « id »
    bool supprimer() const;    // DELETE du rendez-vous d'identifiant « id »

    // Chaque ligne : ID_RDV, PRIORITE, DUREE, TYPE, SALLE, HEURE (HH:mm), DATE (dd/MM/yyyy),
    //                NOM animal, ID_ANIMAL, ID_EMPLOYE, NOM employé
    static QList<QStringList> afficher();

    // ----- Outils (requêtes qui ne concernent pas un seul objet) -----
    static bool animalExiste(int id);
    static bool employeExiste(int id);
    static int  prochainId();                                   // MAX(ID_RDV) + 1
    static QList<QPair<int, QString>> listerAnimaux();          // (ID_ANIMAL, NOM_ANIMAL)
    static QList<QPair<int, QString>> listerEmployes();         // (ID_EMPLOYE, NOM PRENOM)
    static QStringList listerSalles();                          // salles déjà utilisées
    static QList<QPair<QString, int>> compterPar(const QString &colonne);  // TYPE_RDV, PRIORITE ou SALLE

    static QString getDerniereErreur();
};

#endif // RENDEZVOUS_H