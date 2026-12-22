/**
 * @file app.h
 * @brief Programme de la WB09KE. Appelé par les zones USER CODE de main.c.
 *
 * Relie le service Bluetooth « ArmCtrl » à la RA4E2. Les trois boutons marchent aussi :
 *   B1 : couple actif ou relâché ; en DEFAUT, acquitte le défaut
 *   B2 : ouvre ou ferme la pince
 *   B3 : STOP
 *
 * LED bleue : clignote, visible en Bluetooth ; fixe, un client est connecté. LED verte : la RA4E2 répond. LED rouge : bras en défaut.
 * Port série USB (115 200 bauds) : une ligne d'état par seconde, les nouvelles du
 * Bluetooth et le résultat de chaque commande.
 */
#ifndef APP_H
#define APP_H

void app_demarrer(void);

/** @brief Un tour de la boucle principale. */
void app_cycle(void);

#endif /* APP_H */
