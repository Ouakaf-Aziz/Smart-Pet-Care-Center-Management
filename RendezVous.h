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

// ===========================================================================
//  Classe RendezVous : un objet = un rendez-vous (une ligne de la table Oracle RENDEZ_VOUS).
//
//  Organisation de la classe :
//    - private  : les attributs (+ quelques outils internes en fin de classe)
//    - public   : constructeurs, getters, setters, CRUD, métiers de l'objet,
//                 lectures SQL (static), statistiques et boutons de la page
//
//  Règle d'écriture : une méthode qui agit sur UN rendez-vous n'est pas « static » et ne reçoit
//  pas ses données en paramètres : elle utilise les attributs de l'objet (this).
// ===========================================================================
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

    static QString derniereErreur;   // dernier message d'erreur (SQL, e-mail...)

public:
    // Critères de tri de la liste (voir afficher). Le numéro correspond à l'ordre de la liste déroulante.
    enum Tri { ParId = -1, ParDate, ParHeure, ParAnimal, ParPriorite, ParDuree };

    // ======================= 1. Constructeurs =======================
    RendezVous();
    RendezVous(int id, const QString &priorite, int duree, const QString &type,
               const QString &salle, const QTime &heure, const QDate &date,
               int idAnimal, int idEmploye);

    // ======================= 2. Getters =======================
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

    // ======================= 3. Setters =======================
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

    // ======================= 4. CRUD (agissent sur l'objet courant) =======================
    bool ajouter() const;          // INSERT
    bool modifier() const;         // UPDATE du rendez-vous d'identifiant « id »
    bool supprimer() const;        // DELETE du rendez-vous d'identifiant « id »
    bool confirmer() const;        // UPDATE du STATUT_RDV -> « confirmé » pour l'identifiant « id »
    bool charger(int idRdv);       // SELECT : remplit l'objet avec le rendez-vous « idRdv » de la base

    // ======================= 5. Métiers de l'objet =======================
    // Conflits avec les rendez-vous déjà enregistrés (même salle, même employé ou même animal sur un
    // créneau qui se chevauche ; rendez-vous annulés ignorés). Liste vide = aucun conflit.
    QStringList conflits() const;

    // Créneaux libres pour CE rendez-vous : on utilise sa durée, sa salle, son employé, son animal et
    // sa priorité, et on ignore lui-même (même id). Au moins une salle ou un employé est nécessaire.
    //   priorité normale : pas de 15 min sur 30 jours
    //   urgent           : pas de 5 min sur 7 jours
    //   très urgent      : comme urgent + la pause de 12:00 à 13:00 est autorisée
    QList<QDateTime> creneauxLibres(const QDate &depuis, int max = 6) const;

    // Créneaux proposés selon la priorité : paires (début du créneau, ID_EMPLOYE).
    // Très urgent sans employé choisi : tous les employés sont essayés, les créneaux les plus proches d'abord.
    QList<QPair<QDateTime, int>> proposerCreneaux(const QDate &depuis, int max = 6) const;

    // E-mail du propriétaire de l'animal du rendez-vous (vide si introuvable)
    QString emailProprietaire() const;

    // Vérification de l'e-mail par code : envoie un code au propriétaire de l'animal, ouvre la fenêtre
    // de saisie et retourne true seulement si le code est correct.
    //   action : ex. « Ajout d'un rendez-vous »
    bool verifierEmail(QWidget *parent, const QString &action) const;

    // ======================= 6. Lectures SQL (static) =======================
    // Chaque ligne : ID_RDV, PRIORITE, DUREE, TYPE, SALLE, HEURE (HH:mm), DATE (dd/MM/yyyy),
    //                NOM animal, ID_ANIMAL, ID_EMPLOYE, NOM employé, STATUT_RDV
    // Recherche et tri sont exécutés PAR ORACLE (WHERE ... LIKE / ORDER BY) :
    //   recherche : texte cherché dans le NOM de l'animal (vide = pas de filtre ; sans majuscules ni accents)
    //   tri       : voir l'énumération Tri (ParId par défaut)
    static QList<QStringList> afficher(const QString &recherche = QString(), Tri tri = ParId);

    static bool animalExiste(int id);
    static bool employeExiste(int id);
    static int  prochainId();                                   // MAX(ID_RDV) + 1
    static QList<QPair<int, QString>> listerAnimaux();          // (ID_ANIMAL, NOM_ANIMAL)
    static QList<QPair<int, QString>> listerEmployes();         // (ID_EMPLOYE, NOM PRENOM)
    static QStringList listerSalles();                          // salles déjà utilisées

    // ======================= 7. Statistiques =======================
    static QList<QPair<QString, int>> compterPar(const QString &colonne);  // TYPE_RDV, PRIORITE, SALLE ou STATUT_RDV
    static QList<QPair<QString, int>> compterParMois();         // ("MM/YYYY", nombre)
    static QList<QPair<QString, QString>> indicateurs();        // chiffres clés (libellé, valeur)

    // ======================= 8. Boutons de la page « Gestion des rendez-vous » =======================
    // « page » = ui->pageRDV (le tableau et les champs du formulaire y sont retrouvés par leur nom)
    static void afficherStatistiques(QWidget *parent);   // bouton « Statistiques »
    static bool confirmerRdv(QWidget *page);             // bouton « Confirmer RDV » (true si au moins un RDV confirmé)
    static void calendrierIntelligent(QWidget *page);    // bouton « Calendrier intelligent »
    static void colorerStatuts(QTableWidget *table);     // lignes confirmées en vert (après chaque rechargement)

    // ======================= 9. Petits outils =======================
    static bool estConfirme(const QString &statut);      // « confirmé » (avec ou sans accent)
    static int  niveauPriorite(const QString &priorite); // 0 = normal, 1 = urgent, 2 = très urgent
    static bool emailValide(const QString &email);       // format d'une adresse e-mail
    static QString getDerniereErreur();

private:
    // ----- Outils internes (réservés à la classe) -----
    QString decrire() const;    // « RDV 05 : vaccination, le 22/11/2026 à 09:00 (30 min), salle 1 »
    static bool envoyerEmail(const QString &destinataire, const QString &sujet,
                             const QString &texte, const QString &html);   // en cas d'échec : derniereErreur
};

#endif // RENDEZVOUS_H
