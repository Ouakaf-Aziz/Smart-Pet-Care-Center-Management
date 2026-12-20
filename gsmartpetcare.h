#ifndef GSMARTPETCARE_H
#define GSMARTPETCARE_H

#include <QMainWindow>
#include <QMap>
#include <QObject>
#include <QPair>
#include <QVector>
#include <QWidget>
#include <QStringList>
#include <QVariant>

#include "service.h"
// ===== Connexion (employés lus dans Oracle) + widgets de graphiques =====
#include <QColor>
#include <QCryptographicHash>
#include <QDate>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QMap>
#include <QObject>
#include <QPair>
#include <QRandomGenerator>
#include <QRect>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <memory>

// ============================================================================
// donneesemployes
// ============================================================================
// Un employé de la clinique Pet Nova.
struct Employe
{
    int     id = 0;
    QString nom;
    QString prenom;
    QString email;
    QString adresse;
    QString telephone;
    double  salaire = 0.0;
    QDate   dateEmbauche;
    QString statut;         // Actif ou Inactif
    QString poste;          // détermine aussi le rôle / les privilèges
    QString motDePasse;     // JAMAIS en clair : "sel$hachage" (voir Emp::hacher)

};

// Ce qu'un employé a le droit de faire, selon son poste.
struct Droits
{
    bool ajouter       = false;
    bool modifier      = false;
    bool supprimer     = false;
    bool voirSalaires  = false;
    bool exporter      = false;
    bool statistiques  = true;
    bool gererPrivileges = false;   // réservé au Responsable RH, jamais modifiable
};

// Données en mémoire (aucune base de données : tout est perdu à la fermeture).
struct BaseEmployes
{
    QVector<Employe> employes;
    int prochainId = 1;

    Employe *trouver(int id)
    {
        for (Employe &e : employes)
            if (e.id == id)
                return &e;
        return nullptr;
    }
    const Employe *trouver(int id) const
    {
        for (const Employe &e : employes)
            if (e.id == id)
                return &e;
        return nullptr;
    }
    const Employe *trouverParEmail(const QString &email) const
    {
        for (const Employe &e : employes)
            if (e.email.compare(email.trimmed(), Qt::CaseInsensitive) == 0)
                return &e;
        return nullptr;
    }
    // Privilèges par rôle (= poste) modifiés depuis l'interface. Un poste absent de cette table
    // garde ses droits par défaut (Emp::droitsParDefaut).

    Droits droits(const QString &poste) const;                  // droits effectifs d'un poste

    int nombreResponsablesRH() const
    {
        int n = 0;
        for (const Employe &e : employes)
            if (e.poste == QLatin1String("Responsable RH"))
                ++n;
        return n;
    }
};

namespace Emp {

inline QStringList postes()
{
    return { QStringLiteral("Responsable RH"), QStringLiteral("Comptable"),
             QStringLiteral("Vétérinaire"),    QStringLiteral("Assistant vétérinaire"),
             QStringLiteral("Réceptionniste"), QStringLiteral("Toiletteur") };
}

inline QStringList statuts()
{
    return { QStringLiteral("Actif"), QStringLiteral("Inactif") };
}

// Droits PAR DÉFAUT d'un rôle (= le poste de l'employé). Ils sont attribués automatiquement
// selon le poste (personne ne les modifie : l'écran « Rôles et privilèges » est en consultation seule).
inline Droits droitsParDefaut(const QString &poste)
{
    Droits d;
    if (poste == QLatin1String("Responsable RH")) {        // accès total
        d.ajouter = d.modifier = d.supprimer = true;
        d.voirSalaires = d.exporter = d.statistiques = true;
        d.gererPrivileges = true;
    } else if (poste == QLatin1String("Comptable")) {      // lecture + salaires + exports
        d.voirSalaires = d.exporter = d.statistiques = true;
    } else {                                               // consultation seule, sans salaires
        d.statistiques = true;
    }
    return d;
}

// Mot de passe : SHA-256 avec un sel aléatoire. Format stocké : "sel$hachage".
inline QString hacherAvecSel(const QString &sel, const QString &mdp)
{
    return QString::fromLatin1(
        QCryptographicHash::hash((sel + mdp).toUtf8(), QCryptographicHash::Sha256).toHex());
}

inline QString hacher(const QString &mdp)
{
    const QString sel = QString::number(QRandomGenerator::global()->generate64(), 16);
    return sel + QLatin1Char('$') + hacherAvecSel(sel, mdp);
}

inline bool verifier(const QString &mdp, const QString &stocke)
{
    const int i = stocke.indexOf(QLatin1Char('$'));
    if (i <= 0)
        return false;
    return hacherAvecSel(stocke.left(i), mdp) == stocke.mid(i + 1);
}

} // namespace Emp

// Les droits d'un employé sont déterminés automatiquement par son poste.
inline Droits BaseEmployes::droits(const QString &poste) const
{
    return Emp::droitsParDefaut(poste);
}


// ============================================================================
// employe
// ============================================================================
class EmployeSQL
{
public:
    // Lecture seule des employés dans Oracle (utilisée par la page de connexion).
    static QSqlQueryModel* afficher();
};


// ============================================================================
// barchart
// ============================================================================
// Diagramme en barres : vertical (histogramme) ou horizontal.
class BarChart : public QWidget
{
    Q_OBJECT
public:
    enum Orientation { Vertical, Horizontal };

    explicit BarChart(QWidget *parent = nullptr);

    // ex. { {"0 - 25", 3}, {"25 - 50", 4} }
    void setData(const QVector<QPair<QString, double>> &data,
                 Orientation orientation = Vertical,
                 const QString &suffixeValeur = QString(),
                 const QColor &couleur = QColor("#0F766E"));

    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString formater(double v) const;

    QVector<QPair<QString, double>> m_data;
    Orientation m_orientation = Vertical;
    QString m_suffixe;
    QColor m_couleur;
};


// ============================================================================
// donutchart
// ============================================================================
// Cercle (anneau) de statistiques avec le total au centre et une légende à droite.
class DonutChart : public QWidget
{
    Q_OBJECT
public:
    explicit DonutChart(QWidget *parent = nullptr);

    // ex. { {"Consultation", 5}, {"Vaccination", 3} }
    void setData(const QMap<QString, int> &data);
    void clear();
    void setUnite(const QString &unite);   // texte sous le total (par défaut « services », « employés » pour les employés)

    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QMap<QString, int> m_data;
    QVector<QColor> m_colors;
    QString m_unite = QStringLiteral("services");
};


// ============================================================================
// linechart
// ============================================================================
// Courbe d'évolution (ex. recrutements par année d'embauche).
class LineChart : public QWidget
{
    Q_OBJECT
public:
    explicit LineChart(QWidget *parent = nullptr);

    // ex. { {"2019", 1}, {"2020", 2}, {"2021", 3} }
    void setData(const QVector<QPair<QString, double>> &data,
                 const QColor &couleur = QColor("#0F766E"));

    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<QPair<QString, double>> m_data;
    QColor m_couleur;
};


// ============================================================================
// connexion
// ============================================================================
class QPushButton;
class QWidget;
namespace Ui { class GSmartPetCare; }

// Page d'authentification (pageLogin de gsmartpetcare.ui).
// Deux façons de se connecter, réservées aux employés de la liste (Oracle) au statut « Actif » :
//  - identifiant (ID de l'employé, ou son email) + mot de passe ;
// Émet connecte(id) quand l'employé est identifié, abandon() après 5 échecs.
class Connexion : public QObject
{
    Q_OBJECT

public:
    Connexion(Ui::GSmartPetCare *ui, BaseEmployes &base, QWidget *fenetre);

signals:
    void connecte(int employeId);
    void abandon();

private slots:
    void onConnecter();

private:
    void chargerEmployes();                                   // employés Oracle
    const Employe *trouverEmploye(const QString &identifiant) const;
    void afficherErreur(const QString &message);
    void echec(const QString &message);                       // compte les essais ratés
    void reussir(int employeId);

    Ui::GSmartPetCare *ui;
    QWidget *m_fenetre;
    BaseEmployes &m_base;
    int m_essais = 0;
};


// Charge les employés de démonstration dans la base (à appeler une fois au démarrage).
void chargerEmployesDemo(BaseEmployes &base);
// =======================================================================

#include "arduino.h"          // AJOUT atelier Arduino

QT_BEGIN_NAMESPACE
namespace Ui { class GSmartPetCare; }
class QComboBox;
class QLineEdit;
class QCheckBox;
class QDialog;
class QResizeEvent;
class QLabel;
class QTimer;
class QGraphicsOpacityEffect;
class QPropertyAnimation;
QT_END_NAMESPACE

// Fenêtre principale : navigation entre les pages + modules.
//   - PAGE DE CONNEXION : mot de passe (classe Connexion, ci-dessus)
//   - ARDUINO           : contrôle d'accès RFID (classe Arduino, arduino.h)
//   - MODULE SERVICE    : gestion, historique, statistiques + rappels SMS (classes en bas de ce fichier)
//   - Employés, Rendez-vous, Animaux : interface seulement (aucun code métier)
class GSmartPetCare : public QMainWindow
{
    Q_OBJECT

public:
    explicit GSmartPetCare(QWidget *parent = nullptr);
    ~GSmartPetCare();

private slots:
    void onConnecte(int employeId);      // l'employé vient de se connecter

private:
    Ui::GSmartPetCare *ui;
    Arduino A;             // objet Arduino (atelier)

    // Petite notification (toast) affichee dans la fenetre puis masquee automatiquement
    void afficherNotification(const QString &texte, bool succes);
    QLabel *m_toast = nullptr;
    QTimer *m_toastTimer = nullptr;
    QGraphicsOpacityEffect *m_toastEffet = nullptr;
    QPropertyAnimation *m_toastAnim = nullptr;

    BaseEmployes m_baseEmployes;         // employés utilisés par la page de connexion
    Connexion *m_connexion = nullptr;

    // Indices des pages du QStackedWidget principal « stackedWidget » du .ui
    enum Page { PageLogin = 0, PageAccueil = 1, PageVisage = 2 };

    // Pages de la zone de contenu (QStackedWidget « stackContenu » du .ui)
    enum Contenu {
        ContenuAccueil = 0, ContenuServices = 1, ContenuRDV = 2,
        ContenuEmployes = 3, ContenuStatsEmployes = 4, ContenuPrivileges = 5,
        ContenuAnimaux = 6
    };

    // Affiche une page du contenu et met en surbrillance le bouton du menu correspondant
    void afficherContenu(int index);
};

// ###########################################################################
// ### MODULE SERVICE : vues (la zone Service du .cpp contient leur code) ####
// ###########################################################################

// ===========================================================================
// VUES DU MODULE SERVICES : l'interface est entièrement définie dans gsmartpetcare.ui (Qt Designer).
// Ces classes ne font que piloter les widgets (connexions, remplissage, appels au modèle).
// AUCUNE requête SQL ici : tout passe par la classe Service (modèle).
// ===========================================================================

class HistoriqueServices;
class StatistiquesServices;

// Page « Gestion des services » (pageServices).
class GestionServices : public QObject
{
    Q_OBJECT

public:
    // ui      : interface de la fenêtre principale (contient la page des services)
    // fenetre : fenêtre principale, utilisée comme parent des boîtes de message
    GestionServices(Ui::GSmartPetCare *ui, QWidget *fenetre, QObject *parent = nullptr);

private slots:
    void onEnregistrer();
    void onAnnuler();
    void onExporterPdf();
    void onHistorique();
    void onStatistiques();               // ouvre la page des statistiques
    void refreshTable();                 // recherche + filtre + tri

private:
    void afficherHistorique(int animalId = -1);   // ouvre la fenêtre Historique (sur cet animal si animalId >= 0)
    void chargerDepuisBase();            // Read : demande la liste au modèle Service
    void viderFormulaire();
    void remplirFormulaire(const Service &s);
    void modifierService(int serviceId);
    void supprimerService(int serviceId);
    void ajouterBoutonsLigne(int ligne, int serviceId);   // boutons Modifier / Supprimer de la colonne « Actions »
    const Service *trouver(int id) const;

    Ui::GSmartPetCare *ui;
    QWidget *m_fenetre;
    QVector<Service> m_services;         // copie en mémoire de la table SERVICE
    Service m_etmp;                      // objet du modèle pour appeler supprimer(int)
    int m_currentId = -1;                // -1 = mode « Ajouter » ; sinon id du service en cours de modification
    HistoriqueServices *m_historique = nullptr;
    StatistiquesServices *m_statistiques = nullptr;
};


// Page « Historique des services rendus à chaque animal » (pageHistoriqueServices).
// Les données viennent d'Oracle (ANIMAL, RENDEZ_VOUS, INCLURE, SERVICE) via la classe Service :
// recherche, filtre, tri et statistiques sont calculés en SQL.
// Le formulaire d'ajout / modification d'un service rendu est le panneau « frameSaisieRendu ».
class HistoriqueServices : public QObject
{
    Q_OBJECT

public:
    HistoriqueServices(Ui::GSmartPetCare *ui, const QVector<Service> &services,
                       QWidget *fenetre, QObject *parent = nullptr);

    // Affiche la page. animalIdInitial : animal à afficher d'emblée (-1 = le premier de la liste)
    void ouvrir(int animalIdInitial = -1);

private slots:
    void refreshAnimaux();
    void refreshHistorique();

    void onAjouterRendu();
    void onModifierRendu();
    void onSupprimerRendu();
    void onEnregistrerRendu();           // bouton « Enregistrer » du panneau de saisie
    void onServiceRenduChange();         // le prix proposé suit le service choisi
    void onExporterPdf();

private:
    void configurerColonnes();           // modes de redimensionnement des colonnes
    void remplirFiltreType();
    void majBoutons();
    void ouvrirSaisie(const Service &r, const QVector<RendezVous> &rdvs);
    void fermerSaisie();
    void basculerSaisie(bool ouverte);

    const Animal *trouverAnimal(int id) const;
    const Service *trouverRendu(int idRdv, int idService) const;
    const Service *trouverService(int id) const;
    int animalCourantId() const;
    bool renduCourant(int &idRdv, int &idService) const;   // false si aucune ligne sélectionnée

    Ui::GSmartPetCare *ui;
    const QVector<Service> &m_services;
    QWidget *m_fenetre;
    QVector<Animal> m_animaux;                  // dernier résultat de la recherche (classe Animal)
    QVector<Service> m_rendus;                  // dernier historique affiché (services rendus)

    QDialog *m_dialogue = nullptr;              // fenêtre centrée (fermée par la croix)

    // état du panneau de saisie
    bool m_edition = false;
    Service m_renduEnCours;
    int m_ancienIdService = 0;
};


// Page « Statistiques » (pageStatistiquesServices) :
//  - anneau : répartition des services par type
//  - histogramme : nombre de services par tranche de prix
//  - barres horizontales : durée moyenne par type de service
// Les données sont lues par Service::statistiques() (SQL) ; cette classe ne fait que les afficher.
class StatistiquesServices : public QObject
{
    Q_OBJECT

public:
    StatistiquesServices(Ui::GSmartPetCare *ui, QWidget *fenetre, QObject *parent = nullptr);
    void ouvrir();

private:
    void calculer();

    Ui::GSmartPetCare *ui;
    QWidget *m_fenetre;
    QDialog *m_dialogue = nullptr;              // fenêtre centrée (fermée par la croix)
};


// Widget de dessin des graphiques. Il est placé dans gsmartpetcare.ui comme « widget promu » :
// position, taille et cadre sont définis dans Qt Designer ; le code ne fait que dessiner.
class GraphiqueService : public QWidget
{
    Q_OBJECT

public:
    explicit GraphiqueService(QWidget *parent = nullptr);

    void setAnneau(const QMap<QString, int> &data);
    void setBarresVerticales(const QVector<QPair<QString, double>> &data);
    void setBarresHorizontales(const QVector<QPair<QString, double>> &data);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    enum Mode { Anneau, BarresVerticales, BarresHorizontales };
    void setBarres(Mode mode, const QVector<QPair<QString, double>> &data);

    Mode m_mode = Anneau;
    QStringList m_labels;
    QVector<double> m_values;
};

#endif // GSMARTPETCARE_H
