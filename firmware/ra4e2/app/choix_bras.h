/**
 * @file choix_bras.h
 * @brief Faux bras ou vrais servos : le seul fichier à changer pour passer de l'un à l'autre.
 *
 * 0 : faux bras (demo/). Le bus des servos est libre : la console peut l'essayer (`bus`, `bus boucle`).
 * 1 : vrais servos (taches/bras_servos).
 *
 * Tant que BRAS_CALIBRE vaut 0, les servos sont lus mais leur couple reste coupé : « maintien » est
 * refusé. Ne le mettre à 1 qu'avec les sens et la pince relevés sur le vrai bras (doc 08 § 5).
 */
#ifndef CHOIX_BRAS_H
#define CHOIX_BRAS_H

#define BRAS_REEL 0

/* Servos montés, bit (id - 1). Banc de la phase 1 : ID 2 et 3. Bras complet : 0x3F. */
#define BRAS_SERVOS_PRESENTS 0x06U

/* Calibrage : À RELEVER. */
#define BRAS_CALIBRE 0
#define BRAS_SENS                                                                                                 \
    {                                                                                                             \
        SERVO_SENS_DIRECT, SERVO_SENS_DIRECT, SERVO_SENS_DIRECT, SERVO_SENS_DIRECT, SERVO_SENS_DIRECT             \
    }
#define BRAS_PINCE_PAS_FERMEE  2048U
#define BRAS_PINCE_PAS_OUVERTE 3072U

#endif /* CHOIX_BRAS_H */
