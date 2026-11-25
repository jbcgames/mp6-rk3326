Starlit Party RK3326 / PortMaster (Mario Party 6 Native Port)
================================================================

Aviso legal:
  Este paquete NO contiene ningun archivo protegido por derechos de autor ni
  datos extraidos del disco original (se compila con MP6_NO_DISC_ASSETS=1).
  Debes aportar tu propia copia legal de Mario Party 6 (USA, GP6E01).

Instalacion en PortMaster (RK3326 / Mali-G31):
  1. Copia "Mario Party 6.sh" y la carpeta "mp6/" dentro de /roms/ports/.
  2. Coloca tu imagen de disco legal (USA GP6E01) en:
       /roms/ports/mp6/game.rvz   (o .iso / .gcm)
  3. Inicia "Mario Party 6" desde EmulationStation -> Ports.
  4. Combinacion para salir al menu en cualquier momento: Select + Start.

Notas de rendimiento:
  - El juego corre a 60 Hz logicos con renderizado adaptativo (~30 FPS en
    tableros y minijuegos, configurado por defecto mediante MP6_RENDER_SKIP=1).
  - Si deseas forzar renderizado completo sin salto de frames, exporta
    MP6_RENDER_SKIP=0 en mp6/MP6.sh.
  - Los 81 minijuegos del juego estan habilitados y jugables.
  - Las partidas guardadas se almacenan como archivos GameCube .gci dentro de
    /roms/ports/mp6/saves/USA/Card A/.
