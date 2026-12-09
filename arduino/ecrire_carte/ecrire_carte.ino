// ============================================================================
//  ECRIRE L'ID D'UN EMPLOYE DANS UNE CARTE RFID (RC522 + MIFARE Classic 1K)
//  1) Televerser, ouvrir le moniteur serie : 9600 bauds, "Nouvelle ligne"
//  2) Taper l'ID (ex : 12) puis Entree
//  3) Poser la carte a plat sur le RC522 : l'ID est ecrit dans le bloc 4
//  Cablage (Uno/Nano) : SDA=10, SCK=13, MOSI=11, MISO=12, RST=9, 3.3V, GND
// ============================================================================
#include <SPI.h>
#include <MFRC522.h>

#define SS_PIN   10
#define RST_PIN   9
#define BLOC_ID   4   // jamais le bloc 0, ni un bloc de fin de secteur (3, 7, 11...)

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key cle;

long idAEcrire = 0;
unsigned long dernierRappel = 0;

void demanderID() {
  idAEcrire = 0;
  Serial.println();
  Serial.println(F("Tapez l'ID de l'employe puis Entree :"));
}

void setup() {
  Serial.begin(9600);
  while (!Serial) { }
  SPI.begin();
  rfid.PCD_Init();
  delay(50);
  rfid.PCD_SetAntennaGain(rfid.RxGain_max);

  for (byte i = 0; i < 6; i++) cle.keyByte[i] = 0xFF;   // cle d'usine

  // Verification du lecteur
  byte v = rfid.PCD_ReadRegister(rfid.VersionReg);
  Serial.print(F("Version du RC522 : 0x"));
  Serial.println(v, HEX);
  if (v == 0x00 || v == 0xFF) {
    Serial.println(F("ERREUR : lecteur non detecte ! Verifiez le cablage et l'alimentation 3.3V."));
    while (true) { }   // arret : inutile de continuer
  }
  Serial.println(F("Lecteur OK."));
  demanderID();
}

void loop() {
  // ---- Etape 1 : lire l'ID tape dans le moniteur serie ----
  if (idAEcrire == 0) {
    if (Serial.available()) {
      String s = Serial.readStringUntil('\n');
      s.trim();
      long valeur = s.toInt();
      if (valeur > 0) {
        idAEcrire = valeur;
        Serial.print(F("ID = "));
        Serial.print(idAEcrire);
        Serial.println(F(" : posez la carte sur le lecteur..."));
        dernierRappel = millis();
      } else {
        Serial.println(F("ID invalide : tapez un nombre superieur a 0."));
      }
    }
    return;
  }

  // ---- Etape 2 : attendre la carte ----
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) {
    if (millis() - dernierRappel > 5000) {
      dernierRappel = millis();
      Serial.println(F("... en attente de la carte (a plat, 1-2 cm de l'antenne)"));
    }
    return;
  }

  // ---- Infos sur la carte ----
  MFRC522::PICC_Type type = rfid.PICC_GetType(rfid.uid.sak);
  Serial.print(F("Carte detectee : "));
  Serial.println(rfid.PICC_GetTypeName(type));

  if (type != MFRC522::PICC_TYPE_MIFARE_MINI &&
      type != MFRC522::PICC_TYPE_MIFARE_1K &&
      type != MFRC522::PICC_TYPE_MIFARE_4K) {
    Serial.println(F("ERREUR : carte non compatible (il faut une MIFARE Classic)."));
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    delay(1500);
    return;   // l'ID est conserve, on peut essayer une autre carte
  }

  // ---- Etape 3 : preparer le bloc (ID en texte, complete par des espaces) ----
  byte bloc[16];
  String texte = String(idAEcrire);
  for (byte i = 0; i < 16; i++) bloc[i] = (i < texte.length()) ? texte[i] : ' ';

  // ---- Authentification + ecriture ----
  MFRC522::StatusCode st = rfid.PCD_Authenticate(
      MFRC522::PICC_CMD_MF_AUTH_KEY_A, BLOC_ID, &cle, &(rfid.uid));
  if (st != MFRC522::STATUS_OK) {
    Serial.print(F("ERREUR authentification : "));
    Serial.println(rfid.GetStatusCodeName(st));
    Serial.println(F("(la cle de la carte n'est probablement pas FF FF FF FF FF FF)"));
  } else {
    st = rfid.MIFARE_Write(BLOC_ID, bloc, 16);
    if (st != MFRC522::STATUS_OK) {
      Serial.print(F("ERREUR ecriture : "));
      Serial.println(rfid.GetStatusCodeName(st));
    }
  }

  // ---- Verification par relecture ----
  bool succes = false;
  if (st == MFRC522::STATUS_OK) {
    byte tampon[18];
    byte taille = sizeof(tampon);
    st = rfid.MIFARE_Read(BLOC_ID, tampon, &taille);
    if (st == MFRC522::STATUS_OK && memcmp(tampon, bloc, 16) == 0) {
      succes = true;
    } else {
      Serial.println(F("ERREUR : la relecture ne correspond pas."));
    }
  }

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();

  if (succes) {
    Serial.print(F("OK : ID "));
    Serial.print(idAEcrire);
    Serial.println(F(" ecrit et verifie dans la carte."));
    demanderID();
  } else {
    Serial.println(F("Echec : retirez la carte puis reposez-la pour reessayer."));
    delay(1500);
  }
}
