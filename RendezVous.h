#ifndef RENDEZVOUS_H
#define RENDEZVOUS_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>
#include <QDate>
#include <QTime>
#include <QDateTime>
#include <QVector>

QT_BEGIN_NAMESPACE
class QWidget;
class QTableWidget;
QT_END_NAMESPACE

// Classe RendezVous : un objet = un rendez-vous (une ligne de la table Oracle RENDEZ_VOUS).
// Elle contient aussi la logique des boutons « Statistiques », « Confirmer RDV »
// et « Calendrier intelligent » (méthodes statiques) : aucune autre classe n'est nécessaire.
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
    QString statut = QStringLiteral("en attente");   // STATUT_RDV : « en attente » ou « confirmé »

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
    QString getStatut() const    { return statut; }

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
    void setStatut(const QString &v)     { statut = v; }

    // ----- Compatibilité module Service (historique des services rendus) -----
    // Un service rendu est rattaché à son rendez-vous (idRdv, dateRdv, typeRdv).
    int     getIdRdv() const               { return id; }
    QDate   getDateRdv() const             { return date; }
    QString getTypeRdv() const             { return type; }
    void    setIdRdv(int v)                { id = v; }
    void    setDateRdv(const QDate &v)     { date = v; }
    void    setTypeRdv(const QString &v)   { type = v; }
    // Rendez-vous d'un animal (le plus récent d'abord) : chaque objet porte id, date, type.
    static QVector<RendezVous> rendezVousAnimal(int idAnimal);

    // ----- CRUD (agissent sur l'objet courant) -----
    bool ajouter() const;      // INSERT
    bool modifier() const;     // UPDATE du rendez-vous d'identifiant « id »
    bool supprimer() const;    // DELETE du rendez-vous d'identifiant « id »
    bool confirmer() const;    // UPDATE du STATUT_RDV -> « confirmé » pour l'identifiant « id »

    // Conflits de cet objet avec les rendez-vous déjà enregistrés (même salle, même employé ou même
    // animal sur un créneau qui se chevauche, rendez-vous annulés ignorés). Liste vide = aucun conflit.
    // Utilisé pour BLOQUER l'enregistrement d'un rendez-vous en conflit.
    QStringList conflits() const;

    // Chaque ligne : ID_RDV, PRIORITE, DUREE, TYPE, SALLE, HEURE (HH:mm), DATE (dd/MM/yyyy),
    //                NOM animal, ID_ANIMAL, ID_EMPLOYE, NOM employé, STATUT_RDV
    static QList<QStringList> afficher();

    // ----- Outils (requêtes qui ne concernent pas un seul objet) -----
    static bool animalExiste(int id);
    static bool employeExiste(int id);
    static int  prochainId();                                   // MAX(ID_RDV) + 1
    static QList<QPair<int, QString>> listerAnimaux();          // (ID_ANIMAL, NOM_ANIMAL)
    static QList<QPair<int, QString>> listerEmployes();         // (ID_EMPLOYE, NOM PRENOM)
    static QStringList listerSalles();                          // salles déjà utilisées
    static QList<QPair<QString, int>> compterPar(const QString &colonne);  // TYPE_RDV, PRIORITE, SALLE ou STATUT_RDV
    static QList<QPair<QString, int>> compterParMois();         // ("MM/YYYY", nombre)
    static QList<QPair<QString, QString>> indicateurs();        // chiffres clés (libellé, valeur)

    static bool estConfirme(const QString &statut);             // « confirmé » (avec ou sans accent)

    // Niveau de priorité : 0 = normal (champ vide), 1 = urgent, 2 = très urgent
    static int  niveauPriorite(const QString &priorite);

    // Créneaux libres pour une durée donnée : on évite les rendez-vous qui utilisent la même
    // salle, le même employé ou le même animal. Au moins une salle ou un employé est nécessaire.
    // « niveau » = niveauPriorite() : 0 normal ; 1 urgent (pas de 5 min, 7 jours) ;
    //              2 très urgent (comme urgent + la pause de 12:00 à 13:00 est autorisée).
    static QList<QDateTime> creneauxLibres(const QDate &depuis, int dureeMin,
                                           const QString &salle, int idEmploye,
                                           int idAnimal = 0, int max = 6,
                                           int jours = 30, int exclureId = 0,
                                           int niveau = 0);

    // Créneaux proposés selon la priorité. Retourne des paires (début du créneau, ID_EMPLOYE).
    // Très urgent sans employé choisi : tous les employés sont essayés et les créneaux les plus
    // proches sont renvoyés en premier.
    static QList<QPair<QDateTime, int>> creneauxSelonPriorite(const QDate &depuis, int dureeMin,
                                                              const QString &salle, int idEmploye,
                                                              int niveau, int idAnimal = 0,
                                                              int exclureId = 0, int max = 6);

    // ----- Boutons de la page « Gestion des rendez-vous » -----
    // « page » = ui->pageRDV (le tableau et les champs du formulaire y sont retrouvés par leur nom)
    static void afficherStatistiques(QWidget *parent);   // bouton « Statistiques »
    static bool confirmerRdv(QWidget *page);             // bouton « Confirmer RDV » (true si au moins un RDV confirmé)
    static void calendrierIntelligent(QWidget *page);    // bouton « Calendrier intelligent »
    static void colorerStatuts(QTableWidget *table);     // lignes confirmées en vert (à appeler après chaque rechargement)

    // ----- Vérification de l'e-mail par code (avant ajout / modification / suppression) -----
    static bool emailValide(const QString &email);
    static QString emailProprietaire(int idAnimal);   // ANIMAL.EMAIL_PROPRIETAIRE de l'animal (vide si introuvable)
    static bool envoyerEmail(const QString &destinataire, const QString &sujet,
                             const QString &texte, const QString &html, QString &erreur);
    // Envoie un code à « email », ouvre la fenêtre de saisie et retourne true seulement si le code est correct.
    //   action : ex. « Ajout d'un rendez-vous »     detail : ex. « RDV 05 : vaccination, le 22/11/2026 à 09:00 »
    static bool verifierEmail(QWidget *parent, const QString &email,
                              const QString &action, const QString &detail);

    static QString getDerniereErreur();
};

#endif // RENDEZVOUS_H
