// ============================================================================
//  Controle d'acces RFID : Arduino Uno + RC522 + Servo (porte) + 2 LED
//  La carte contient l'ID de l'employe (ecrit une fois avec ecrire_carte.ino).
//  Communication serie 9600 bauds avec l'application Qt :
//     Arduino -> Qt : "ID:12\n"    (l'ID lu dans la carte)
//     Qt -> Arduino : '1' = l'id existe dans la table EMPLOYE   '0' = n'existe pas
//  Bibliotheque a installer : MFRC522 (GithubCommunity).
//
//  Changements par rapport a la version precedente :
//   - la lecture de la carte est retentee jusqu'a 5 fois si elle echoue
//     (lecteur RC522 parfois capricieux) ;
//   - le servo n'est active que pour ouvrir/fermer la porte, puis detache :
//     il ne tire plus de courant au repos (ce qui perturbait le RC522).
// ============================================================================
#include <SPI.h>
#include <MFRC522.h>
#include <Servo.h>

#define SS_PIN     10   // RC522 SDA   (SCK = 13, MOSI = 11, MISO = 12 : SPI materiel)
#define RST_PIN     9   // RC522 RST
#define PIN_LED_V   6   // LED verte (acces autorise)
#define PIN_LED_R   7   // LED rouge (acces refuse)
#define PIN_SERVO   5   // servo (la porte)
#define BLOC_ID     4   // bloc de la carte qui contient l'ID (meme valeur que ecrire_carte.ino)
#define ESSAIS      5   // nombre maximum de tentatives de lecture par passage de carte

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key cle;    // cle d'usine : FF FF FF FF FF FF
Servo porte;
char data;                  // caractere envoye par Qt

// Lit l'ID ecrit dans le bloc de la carte, avec plusieurs tentatives.
// Retourne 0 si la lecture echoue ou si la carte est vide.
long lireIdCarte() {
  for (byte essai = 0; essai < ESSAIS; essai++) {
    if (essai > 0) {                           // reselectionner la carte avant de reessayer
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      delay(30);
      byte atqa[2];
      byte t = sizeof(atqa);
      if (rfid.PICC_WakeupA(atqa, &t) != MFRC522::STATUS_OK) continue;
      if (!rfid.PICC_ReadCardSerial()) continue;
    }

    byte buffer[18];
    byte taille = sizeof(buffer);

    if (rfid.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A,
                              BLOC_ID, &cle, &(rfid.uid)) != MFRC522::STATUS_OK) continue;
    if (rfid.MIFARE_Read(BLOC_ID, buffer, &taille) != MFRC522::STATUS_OK) continue;

    long id = 0;                               // le bloc contient du texte : "12"
    for (byte i = 0; i < 16; i++) {
      if (buffer[i] < '0' || buffer[i] > '9') break;
      id = id * 10 + (buffer[i] - '0');
    }
    if (id > 0) return id;                     // lecture reussie
  }
  return 0;
}

// Ouvre la porte 3 secondes puis la referme, et detache le servo.
void ouvrirPorte() {
  porte.attach(PIN_SERVO);
  porte.write(90);                             // ouvrir
  delay(3000);
  porte.write(0);                              // refermer
  delay(600);
  porte.detach();                              // plus de courant au repos
}

void setup() {
  Serial.begin(9600);

  pinMode(PIN_LED_V, OUTPUT);
  pinMode(PIN_LED_R, OUTPUT);
  digitalWrite(PIN_LED_V, LOW);
  digitalWrite(PIN_LED_R, LOW);

  porte.attach(PIN_SERVO);                     // fermer la porte une fois au demarrage,
  porte.write(0);                              // avant d'initialiser le lecteur
  delay(700);
  porte.detach();

  SPI.begin();
  rfid.PCD_Init();
  rfid.PCD_SetAntennaGain(rfid.RxGain_max);    // sensibilite maximale
  for (byte i = 0; i < 6; i++) cle.keyByte[i] = 0xFF;
}

void loop() {
  // 1) Une carte est-elle presentee au lecteur ?
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  // 2) Lire l'ID (avec reessais)
  long id = lireIdCarte();
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();

  // 3) Envoyer l'ID a Qt
  while (Serial.available()) Serial.read();
  Serial.print("ID:");
  Serial.println(id);

  // 4) Attendre la reponse de Qt (3 secondes maximum)
  data = '0';                                  // sans reponse : acces refuse
  unsigned long debut = millis();
  while (millis() - debut < 3000) {
    if (Serial.available()) {
      char c = Serial.read();
      if (c == '1' || c == '0') { data = c; break; }
    }
  }

  // 5) Agir selon la reponse
  if (data == '1') {
    digitalWrite(PIN_LED_V, HIGH);
    ouvrirPorte();
    digitalWrite(PIN_LED_V, LOW);
  } else {
    digitalWrite(PIN_LED_R, HIGH);
    delay(2000);
    digitalWrite(PIN_LED_R, LOW);
  }
}
