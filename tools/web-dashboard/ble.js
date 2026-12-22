// Connexion au vrai bras par Web Bluetooth (Chrome ou Edge, sur PC ou Android).
// Même interface que SimulateurBras : connecter, ecrire, lire, deconnecter,
// surNotification(nom, DataView), surDeconnexion().
// Page à servir depuis localhost ou en HTTPS (contexte sécurisé obligatoire).

import { UUID } from './config.js';

const NOTIFICATIONS = ['telemArticulaire', 'telemPose', 'statutPasserelle'];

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

    for (const nom of NOTIFICATIONS) {
      const c = this.caracteristiques[nom];
      if (!c) continue;
      c.addEventListener('characteristicvaluechanged', (e) => this.surNotification?.(nom, e.target.value));
      await c.startNotifications();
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
