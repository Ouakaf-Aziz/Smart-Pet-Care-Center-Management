# Controle d'acces RFID : Arduino + Qt + table EMPLOYE (suit l'atelier 4)

La carte RFID contient l'ID de l'employe. Qt cherche cet ID dans la table EMPLOYE (aucune table a creer).

## Fichiers
| Fichier | Role | Equivalent atelier |
|---|---|---|
| `arduino/ecrire_carte/ecrire_carte.ino` | Ecrit l'ID de l'employe dans une carte (une seule fois par carte), avec verification par relecture | (en plus) |
| `arduino/rfid_acces/rfid_acces.ino` | Lit l'ID de la carte (5 tentatives), l'envoie a Qt, LED + porte | Code Arduino |
| `arduino/test_lecteur/test_lecteur.ino` | Test du lecteur RC522 : version, auto-test, detection de carte | (en plus) |
| `arduino.h` / `arduino.cpp` | Classe `Arduino` (QObject) : port serie **et slot `Arduino::update_label()`** (scenario d'acces), signal `accesTraite()` | Arduino.h / Arduino.cpp |
| `gsmartpetcare.h` / `.cpp` | Objet `A`, connect(`accesTraite` -> `afficherNotification()`), affichage de la notification | MainWindow.h / .cpp |
| `SmartPetCare.pro` | `serialport` + arduino.cpp/.h | QT += serialport |

## Scenario (slot `Arduino::update_label()`, dans arduino.cpp)
1. L'Arduino lit la carte et envoie `ID:12`.
2. Le signal `readyRead()` du port serie declenche `Arduino::update_label()` (connecte dans le constructeur de `Arduino`).
3. Elle lit la ligne recue, cherche l'ID dans EMPLOYE (`STATUT = 'Actif'`).
4. Elle repond `1` (existe) ou `0` (absent) a l'Arduino, puis emet le signal `accesTraite(message, autorise)`.
5. `GSmartPetCare` recoit ce signal et affiche la petite notification (verte ou rouge, 3 s).

## Etapes
1. Installer la bibliotheque MFRC522 dans l'IDE Arduino.
2. Ecrire l'ID dans chaque carte : televerser `ecrire_carte.ino`, ouvrir le moniteur serie (9600, Nouvelle ligne), taper l'ID d'un employe existant (ex : 1), Entree, puis poser la carte a plat sur le lecteur. Message attendu : `OK : ID ... ecrit et verifie dans la carte.`
3. Televerser `rfid_acces.ino` et fermer le moniteur serie.
4. Dans le projet Qt : **Compiler > Nettoyer tout**, **Executer qmake**, compiler, lancer (arduino.h contient maintenant Q_OBJECT).

## Cablage RC522 -> Arduino Uno
| RC522 | Arduino Uno |
|---|---|
| SDA | 10 |
| SCK | 13 |
| MOSI | 11 |
| MISO | 12 |
| RST | 9 |
| 3.3V | 3.3V (jamais 5V) |
| GND | GND |
| IRQ | non connecte |

Servo : signal sur la broche 5. LED verte : broche 6. LED rouge : broche 7.

## Fonctionnement
- Carte avec l'ID d'un employe actif : LED verte, la porte (servo) s'ouvre 3 s, notification verte "Acces autorise : Prenom Nom" en haut de la fenetre (3 s).
- ID absent de la table ou employe inactif : LED rouge, notification rouge "Acces refuse : ID n".
- Lecture ratee ou carte vide (ID 0) : LED rouge, notification "Carte non lue, reposez-la sur le lecteur".

## Remarques
- Cartes MIFARE Classic 1K (celles fournies avec le module RC522), cle d'usine. L'ID est ecrit dans le bloc 4.
- La carte Arduino est detectee automatiquement : Uno d'origine (vendor 9025 / product 67 ou 579) ou clone CH340 (vendor 6790 / product 29987), voir `arduino.cpp`. Si Qt affiche "arduino is not available", la console liste les ports vus avec leurs identifiants : ajoutez-les dans `arduino.h`.
- Fermer le moniteur serie de l'IDE avant de lancer Qt (sinon le port est occupe). Fermer aussi Qt avant de televerser un sketch.
- **Televersement : debrancher les fils du RC522 cote Arduino pendant le televersement**, puis les rebrancher (le lecteur perturbe la liaison USB sur ce montage).
- Version du RC522 au demarrage de `ecrire_carte.ino` : `0xB2`, `0x91`, `0x92` = lecteur OK ; `0x0` ou `0xFF` = fil mal enfonce ou lecteur non alimente.
- Une carte laissee sur le lecteur apres une lecture n'est plus detectee : la retirer 2 s, puis la reposer a plat, immobile 2 a 3 s, a 1-2 cm de la face du RC522.
- Le servo est active seulement pendant l'ouverture, puis detache (il ne tire plus de courant au repos).
- Limite : l'ID est lisible et modifiable sur la carte, donc ce systeme convient pour un projet pedagogique, pas pour une securite reelle.
