/* =========================================
   PETNOVA - SMART CAGE (animal id = 7)
   INPUT  : Zeineb  (capteur -> Arduino -> Qt -> Oracle UPDATE)
   OUTPUT : Linda   (Oracle SELECT -> Qt -> Arduino -> LED + buzzer)

   Branchements :
   Capteur OUT -> D2   (VCC -> 5V, GND -> GND)
   LED rouge   -> D8   (via resistance 220/330 ohms)
   LED verte   -> D9   (via resistance 220/330 ohms)
   Buzzer I/O  -> D10  (VCC -> 5V, GND -> GND)

   Protocole serie (9600 bauds) :
   Arduino -> Qt : "1\n" (present) ou "0\n" (absent)
   Qt -> Arduino : caractere '1' (present) ou '0' (absent)
   ========================================= */

int capteur  = 2;
int ledrouge = 8;
int ledverte = 9;
int buzzer   = 10;

int anciennepresence = -1;   // derniere presence envoyee a Qt
int ancienetat       = -1;   // derniere commande traitee par Arduino

void setup()
{
    Serial.begin(9600);

    pinMode(capteur, INPUT);
    pinMode(ledrouge, OUTPUT);
    pinMode(ledverte, OUTPUT);
    pinMode(buzzer, OUTPUT);

    digitalWrite(ledrouge, LOW);
    digitalWrite(ledverte, LOW);
    digitalWrite(buzzer, LOW);
}

void loop()
{
    // ================= INPUT - ZEINEB =================
    // Le capteur infrarouge renvoie LOW quand il detecte un objet
    int detection = digitalRead(capteur);

    int presence;
    if (detection == LOW)
        presence = 1;
    else
        presence = 0;

    // On n'envoie a Qt que lorsque la presence change
    if (presence != anciennepresence)
    {
        Serial.println(presence);
        anciennepresence = presence;
    }

    // ================= OUTPUT - LINDA =================
    // Commande recue de Qt (valeur lue dans Oracle)
    if (Serial.available() > 0)
    {
        char commande = Serial.read();

        if (commande == '1' && ancienetat != 1)
        {
            digitalWrite(ledverte, HIGH);
            digitalWrite(ledrouge, LOW);

            digitalWrite(buzzer, HIGH);
            delay(500);
            digitalWrite(buzzer, LOW);

            ancienetat = 1;
        }
        else if (commande == '0' && ancienetat != 0)
        {
            digitalWrite(ledverte, LOW);
            digitalWrite(ledrouge, HIGH);

            for (int i = 0; i < 3; i++)
            {
                digitalWrite(buzzer, HIGH);
                delay(1000);

                digitalWrite(buzzer, LOW);
                delay(200);
            }

            ancienetat = 0;
        }
    }

    delay(100);
}
