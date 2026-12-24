// Connexion au vrai bras par Web Bluetooth (Chrome ou Edge, sur PC ou Android).
// Même interface que SimulateurBras : connecter, ecrire, lire, deconnecter,
// surNotification(nom, DataView), surDeconnexion().
// Page à servir depuis localhost ou en HTTPS (contexte sécurisé obligatoire).

import { UUID, COMMANDE, VERSION_APPAIRAGE } from './config.js';
import { encoderCommande, decoderInfo } from './protocole.js';

const NOTIFICATIONS = ['telemArticulaire', 'telemPose', 'statutPasserelle'];

/** Le bras n'accepte pas les commandes de cet appareil (ESB-01). */
export class NonAutorise extends Error {
  constructor() {
    super("cet appareil n'est pas autorisé");
    this.name = 'NonAutorise';
  }
}

export class TransportBle {
  static disponible() {
    return typeof navigator !== 'undefined' && 'bluetooth' in navigator;
  }

  constructor() {
    this.surNotification = null;
    this.surDeconnexion = null;
    this.appareil = null;
    this.caracteristiques = {};
    // Web Bluetooth refuse deux opérations GATT simultanées : on les enchaîne.
    this.file = Promise.resolve();
    this.serie = 0; // change à chaque ordre urgent : ce qui attendait avant n'est pas envoyé
  }

  get nom() {
    return this.appareil?.name ?? 'ArmCtrl';
  }

  async connecter() {
    this.appareil = await navigator.bluetooth.requestDevice({ filters: [{ services: [UUID.service] }] });
    this.appareil.addEventListener('gattserverdisconnected', () => this.surDeconnexion?.());

    const serveur = await this.appareil.gatt.connect();
    const service = await serveur.getPrimaryService(UUID.service);

    for (const [nom, uuid] of Object.entries(UUID)) {
      if (nom === 'service') continue;
      try {
        this.caracteristiques[nom] = await service.getCharacteristic(uuid);
      } catch {
        // Caractéristique absente (firmware plus ancien) : la commande échouera proprement.
      }
    }

    await this.autoriser();

    for (const nom of NOTIFICATIONS) {
      const c = this.caracteristiques[nom];
      if (!c) continue;
      c.addEventListener('characteristicvaluechanged', (e) => this.surNotification?.(nom, e.target.value));
      await c.startNotifications();
    }
  }

  /**
   * Première écriture, avant tout le reste : la Nucleo la refuse tant que la liaison n'est pas
   * sécurisée, et ce refus fait ouvrir au navigateur la fenêtre où taper le code.
   * « Je suis là » ne fait pas bouger le bras.
   */
  async autoriser() {
    const { commande, informations } = this.caracteristiques;
    if (!commande) return;
    try {
      await commande.writeValueWithResponse(encoderCommande(COMMANDE.PRESENCE));
    } catch {
      if (!(await this.sansAppairage(informations))) throw new NonAutorise();
    }
  }

  /** Programme de la Nucleo d'avant l'appairage : l'écriture a échoué pour une autre raison. */
  async sansAppairage(informations) {
    try {
      const version = decoderInfo(await informations.readValue()).versionWb;
      if (!version) return false;
      const k = version.findIndex((v, i) => v !== VERSION_APPAIRAGE[i]);
      return k >= 0 && version[k] < VERSION_APPAIRAGE[k];
    } catch {
      return false; // déconnecté entre-temps, ou valeur pas encore connue
    }
  }

  deconnecter() {
    if (this.appareil?.gatt?.connected) this.appareil.gatt.disconnect();
  }

  enFile(operation) {
    const { serie } = this;
    const resultat = this.file.then(() => {
      if (serie !== this.serie) throw new Error('annulé par STOP');
      return operation();
    });
    this.file = resultat.catch(() => {});
    return resultat;
  }

  caracteristique(nom) {
    const c = this.caracteristiques[nom];
    if (!c) throw new Error(`Caractéristique absente sur le bras : ${nom}`);
    return c;
  }

  ecrire(nom, octets, { sansReponse = false, urgent = false } = {}) {
    const c = this.caracteristique(nom);
    if (urgent) this.serie++;
    return this.enFile(() => (sansReponse ? c.writeValueWithoutResponse(octets) : c.writeValueWithResponse(octets)));
  }

  lire(nom) {
    const c = this.caracteristique(nom);
    return this.enFile(() => c.readValue());
  }
}
