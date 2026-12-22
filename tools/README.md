# tools/

| Dossier | Contenu |
|---|---|
| `servo-setup/` | Script Python (pyserial) pour la carte d'adaptation en USB : PING, attribution des ID, calibrage des servos ([doc 07 § 5](../docs/07-bus-servos.md#5-configuration-des-servos)) |
| `console/` | Terminal de la RA4E2 par le câble de débogage : double-clic sur `console.cmd` ([mode d'emploi](../firmware/ra4e2/README.md#piloter-le-bras-depuis-le-pc)) |
| `console/` | Affichage de la NUCLEO-WB09KE par son câble USB : double-clic sur `passerelle.cmd` ([boutons et LED](../firmware/wb09ke/README.md)) |
| `web-dashboard/` | Interface de pilotage du bras, avec vue 3D et simulation : double-clic sur `interface.cmd` ([mode d'emploi](web-dashboard/README.md)) |
| `plot/` | Scripts Python qui tracent les mesures CSV : trajectoires, écart de suivi, gigue du cycle |
