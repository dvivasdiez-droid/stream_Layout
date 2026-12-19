# Stream Layout (mod de Geode)

Tú ves el nivel en **modo layout** (sin decoración, sin fondo). Medal, TikTok Live
Studio, OBS y Discord ven el nivel **normal**.

## Cómo funciona

1. GD dibuja el frame normal. Eso es lo que capturan tus programas de stream.
2. El mod redibuja la escena en una textura con la decoración y el fondo ocultos.
3. Ese layout se muestra en una ventana encima del juego, transparente al ratón y
   marcada con `WDA_EXCLUDEFROMCAPTURE`, así que Windows la deja fuera de toda captura.

Si Windows no permite excluir la ventana de la captura, el mod se desactiva solo
para que el layout nunca salga en el stream.

## Requisitos

- Windows 10 (2004 o superior) o Windows 11
- Geometry Dash en **ventana o borderless** (no pantalla completa exclusiva)

## Compilar (sin instalar nada)

1. Crea un repositorio en GitHub y sube todo el contenido de esta carpeta.
2. Ve a la pestaña **Actions**. Se ejecuta "Build Mod" solo (o pulsa "Run workflow").
3. Cuando termine, descarga el artefacto **Build Output** y dentro estará
   `tuusuario.streamlayout.geode`.
4. Copia ese archivo a `%LOCALAPPDATA%\GeometryDash\geode\mods\` y reinicia GD.

El id y el autor de mod.json ya están rellenados; no hace falta cambiar nada.

## Compilar en local

Necesitas el Geode CLI y el SDK (https://docs.geode-sdk.org/getting-started/):

```
geode build
```

## Ajustes (en la lista de mods de Geode)

- **Tecla** para activar/desactivar (por defecto F8).
- **Calidad del layout**: 1.0 es máxima calidad, 0.5-0.75 rinde mejor.
- Ocultar fondo / ocultar decoración / color de fondo del layout.

## Problemas conocidos

- El layout se dibuja una vez más por frame, así que cuesta FPS. Baja la calidad si lo notas.
- Si en OBS/Medal ves el layout, avísame: significa que esa captura ignora la exclusión.
- Si el layout se ve con retraso respecto al juego, baja "Calidad del layout".
- Algunos efectos (partículas, shaders de triggers) no se ocultan en el layout.
