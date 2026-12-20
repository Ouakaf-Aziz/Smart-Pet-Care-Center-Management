// Test du lecteur RC522 : affiche la version, fait l'auto-test,
// puis cherche une carte en continu (cartes en veille comprises).
// Moniteur serie : 9600 bauds.
#include <SPI.h>
#include <MFRC522.h>

MFRC522 rfid(10, 9);   // SDA = 10, RST = 9

void setup() {
  Serial.begin(9600);
  SPI.begin();
  rfid.PCD_Init();
  delay(100);

  Serial.print("Version : 0x");
  Serial.println(rfid.PCD_ReadRegister(rfid.VersionReg), HEX);

  Serial.print("Auto-test : ");
  Serial.println(rfid.PCD_PerformSelfTest() ? "OK" : "ECHEC");

  rfid.PCD_Init();                              // reinitialiser apres l'auto-test
  rfid.PCD_SetAntennaGain(rfid.RxGain_max);
  Serial.println("Posez une carte a plat sur le lecteur...");
}

void loop() {
  byte atqa[2];
  byte taille = sizeof(atqa);
  MFRC522::StatusCode st = rfid.PICC_WakeupA(atqa, &taille);

  if (st == MFRC522::STATUS_OK) {
    if (rfid.PICC_ReadCardSerial()) {
      Serial.print("CARTE DETECTEE, UID : ");
      for (byte i = 0; i < rfid.uid.size; i++) {
        Serial.print(rfid.uid.uidByte[i], HEX);
        Serial.print(' ');
      }
      Serial.println();
      Serial.println(rfid.PICC_GetTypeName(rfid.PICC_GetType(rfid.uid.sak)));
    } else {
      Serial.println("Carte vue, mais UID illisible");
    }
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    delay(1000);
  } else {
    static unsigned long t = 0;
    if (millis() - t > 2000) {                  // rappel toutes les 2 s
      t = millis();
      Serial.print("Aucune carte | version lue : 0x");
      Serial.println(rfid.PCD_ReadRegister(rfid.VersionReg), HEX);
    }
  }
  delay(50);
}
