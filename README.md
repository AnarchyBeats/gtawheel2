# PluginWheel (808anarchy)

Rueda estilo GTA 5 para buscar y cargar tus plugins VST3 dentro de FL Studio.

- **PluginWheelFX**: version efecto (ponla en un slot del mixer).
- **PluginWheelINST**: version instrumento (ponla en el Channel rack).

## Uso
1. Abre el plugin: la primera vez escanea tus VST3 solo (carpetas estandar). Usa **+CARPETA** si tienes otros directorios.
2. Pestanas **EFECTOS / INSTRUMENTOS**, 8 plugins por pagina (rueda del raton o flechas).
3. Clic en un sector o tecla **1-8** = carga el plugin en el rack interno (hasta 8 en serie) y abre su ventana.
4. **Clic derecho** en un sector = fijar/desfijar (los fijados salen primero).
5. **TAB** o boton **BUSCAR** = buscador por nombre o fabricante (flechas + Enter).
6. Rack inferior: clic = abrir/cerrar ventana, **B** = bypass, **X** = quitar.

El rack se guarda dentro del proyecto de FL Studio.

## Compilar (GitHub Actions)
Sube el contenido a un repositorio, el workflow `.github/workflows/build-windows.yml`
compila en Windows y deja el artefacto **PluginWheel-VST3-Windows** (carpetas `.vst3` + `Instalar.bat`).
Copia las carpetas `.vst3` a `C:\Program Files\Common Files\VST3` (o ejecuta `Instalar.bat` como administrador).
