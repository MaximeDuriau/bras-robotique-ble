/**
 * @file servo_conv.c
 * @brief Conversions entre les unités du projet et les pas des servos (doc 07 § 5.3).
 *
 * 4096 pas pour 3600 dixièmes de degré, soit 256 / 225 après simplification :
 * tous les produits tiennent largement sur 32 bits.
 */
#include "servo_conv.h"

#include <stddef.h>

#define PAS_PAR_TOUR_REDUIT    256 /* 4096 / 16 */
#define DIXIEMES_PAR_TOUR_REDUIT 225 /* 3600 / 16 */

/* Division arrondie au plus proche, la moitié s'éloignant de zéro. den doit être > 0. */
static int32_t division_arrondie(int32_t num, int32_t den)
{
    return (num >= 0) ? ((num + (den / 2)) / den) : -((-num + (den / 2)) / den);
}

static bool sens_valide(servo_sens_t sens)
{
    return (sens == SERVO_SENS_DIRECT) || (sens == SERVO_SENS_INVERSE);
}

bool servo_conv_angle_vers_pas(int16_t angle, servo_sens_t sens, uint16_t *pas)
{
    if (!sens_valide(sens) || (pas == NULL))
    {
        return false;
    }

    const int32_t ecart = division_arrondie((int32_t)sens * angle * PAS_PAR_TOUR_REDUIT, DIXIEMES_PAR_TOUR_REDUIT);
    const int32_t position = SERVO_CONV_PAS_MILIEU + ecart;
    if ((position < 0) || (position > SERVO_CONV_PAS_MAX))
    {
        return false;
    }

    *pas = (uint16_t)position;
    return true;
}

bool servo_conv_pas_vers_angle(uint16_t pas, servo_sens_t sens, int16_t *angle)
{
    if (!sens_valide(sens) || (angle == NULL) || (pas > SERVO_CONV_PAS_MAX))
    {
        return false;
    }

    /* |pas - 2048| ≤ 2048 donne |angle| ≤ 1800 : le résultat tient sur 16 bits. */
    const int32_t ecart = (int32_t)pas - SERVO_CONV_PAS_MILIEU;
    *angle = (int16_t)division_arrondie((int32_t)sens * ecart * DIXIEMES_PAR_TOUR_REDUIT, PAS_PAR_TOUR_REDUIT);
    return true;
}

bool servo_conv_pince_valide(const servo_conv_pince_t *cal)
{
    return (cal != NULL) && (cal->pas_fermee <= SERVO_CONV_PAS_MAX) && (cal->pas_ouverte <= SERVO_CONV_PAS_MAX) &&
           (cal->pas_fermee != cal->pas_ouverte);
}

bool servo_conv_pince_vers_pas(int16_t ouverture, const servo_conv_pince_t *cal, uint16_t *pas)
{
    if (!servo_conv_pince_valide(cal) || (pas == NULL) || (ouverture < 0) || (ouverture > SERVO_CONV_PINCE_MAX))
    {
        return false;
    }

    /* Interpolation entre les deux extrémités : le résultat reste entre elles, donc dans 0..4095. */
    const int32_t course = (int32_t)cal->pas_ouverte - (int32_t)cal->pas_fermee;
    const int32_t position = cal->pas_fermee + division_arrondie(ouverture * course, SERVO_CONV_PINCE_MAX);

    *pas = (uint16_t)position;
    return true;
}

bool servo_conv_pas_vers_pince(uint16_t pas, const servo_conv_pince_t *cal, int16_t *ouverture)
{
    if (!servo_conv_pince_valide(cal) || (ouverture == NULL) || (pas > SERVO_CONV_PAS_MAX))
    {
        return false;
    }

    int32_t course = (int32_t)cal->pas_ouverte - (int32_t)cal->pas_fermee;
    int32_t ecart = (int32_t)pas - (int32_t)cal->pas_fermee;
    if (course < 0)
    {
        /* Pince montée dans l'autre sens : on se ramène à une course positive. */
        course = -course;
        ecart = -ecart;
    }

    int32_t valeur = division_arrondie(ecart * SERVO_CONV_PINCE_MAX, course);
    if (valeur < 0)
    {
        valeur = 0;
    }
    else if (valeur > SERVO_CONV_PINCE_MAX)
    {
        valeur = SERVO_CONV_PINCE_MAX;
    }

    *ouverture = (int16_t)valeur;
    return true;
}
