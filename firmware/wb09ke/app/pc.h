/**
 * @file pc.h
 * @brief Textes vers le PC par le port série USB (USART1, 115 200 bauds), sans jamais attendre.
 */
#ifndef PC_H
#define PC_H

/** @brief Met un texte dans le tampon. S'il n'y a pas la place, il est perdu en entier. */
void pc_ecrire(const char *texte);

/** @brief Envoie ce que le port peut prendre tout de suite. À appeler à chaque tour. */
void pc_envoyer(void);

#endif /* PC_H */
