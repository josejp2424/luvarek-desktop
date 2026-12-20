# LUVAREK Desktop Environment

**Essora Project · 0.1.7**

Noticias RSS opcionales: activalas en Luvarek Config → Panel → Canales RSS. Essora News viene configurado, pero la función está desactivada de forma predeterminada. Podés añadir, editar o eliminar canales y elegir uno en el calendario. Google News sigue siendo independiente.

*Freedom to Create. Freedom to Explore.*

LUVAREK nació en los primeros tiempos de Essora como la idea de construir nuestro propio entorno de escritorio. No se publicó porque la capa del escritorio estaba incompleta. Los avances de ROX-Filer2-Qt hicieron posible esta versión: gestiona el fondo, los iconos del escritorio y los archivos como proyecto independiente.

Nuestro objetivo es un escritorio GNU/Linux moderno, ligero y configurable, desarrollado en C++20, Qt6 y XCB. Está destinado a Essora y otras distribuciones, sin requerir KDE Frameworks ni systemd.

## Origen y ROX-Filer2-Qt

El proyecto no se abandonó: la idea necesitaba una superficie de escritorio, no solo un gestor de ventanas. Al dejar el fondo, los iconos de unidades y la gestión de archivos a ROX-Filer2-Qt, LUVAREK pudo centrarse en las ventanas, los escritorios, los paneles y la sesión. Ambos proyectos conservan su desarrollo y sus versiones independientes.

LUVAREK tiene su propio gestor de ventanas, supervisor de sesión, panel, menú de aplicaciones, servicio de configuración, centro de control, demonio de notificaciones y agente de autenticación. No es un fork de un escritorio más grande. El diseño prioriza componentes nativos pequeños y actualizaciones por eventos, evitando consultas constantes. Usa herramientas opcionales para composición, bloqueo y audio en lugar de reinventar esas funciones.

## Qué representa el nombre

LUVAREK es un nombre creado, no una palabra histórica. Sus siete letras expresan nuestra filosofía:

- L — Liberty (Libertad)
- U — Unity (Unidad)
- V — Vision (Visión)
- A — Autonomy (Autonomía)
- R — Respect (Respeto)
- E — Exploration (Exploración)
- K — Knowledge (Conocimiento)

Libertad significa elegir cómo funciona tu escritorio; Unidad, lograr que sus componentes sean coherentes. Visión es la dirección del proyecto, Autonomía es evitar dependencias innecesarias y Respeto es conservar las decisiones del usuario y reconocer a los autores originales. Exploración y Conocimiento representan la libertad de experimentar, aprender y compartir mejoras.

## Vista general de ventanas y escritorios

La vista general no es lo mismo que el ajuste de ventanas. Dejá el puntero un instante en la esquina superior izquierda exterior, sin pulsar botones. Aparecerán miniaturas de las ventanas y una fila de escritorios. Pulsá una ventana para activarla, arrastrala a otro escritorio, escribí para buscar o pulsá Esc para regresar. La esquina se puede desactivar en la configuración del panel y no actúa a pantalla completa.

## Ajuste de ventanas y navegación por teclado

Para ajustar una ventana, arrastrala por su barra de título. Los bordes izquierdo y derecho ocupan media pantalla; las cuatro esquinas, un cuarto; el borde superior maximiza. Un contorno anticipa el resultado. Separá una ventana ajustada para restaurarla o redimensioná un borde compartido para modificar ventanas contiguas juntas. Alt+Tab cambia de ventana, Super+D muestra el escritorio y Super+Mayús+Izquierda/Derecha mueve ventanas entre monitores.

Los controles de ventanas incluyen minimizar, maximizar, pantalla completa, mantener encima, mover a otro escritorio y mostrar en todos los escritorios. Con clic derecho en la barra de título se abre el menú de ventana. Super+flechas permite ajustar a mitades, cuartos y maximizar. Config permite definir ancho del marco, altura del título, acento y botones a izquierda o derecha. La posición y el tamaño respetan el monitor y las restricciones de cada aplicación.

## Panel y lanzadores

El panel se organiza desde Config: posición, ancho, altura, tamaños de iconos y orden del menú, lanzadores, tareas, bandeja, reloj, medidor de CPU, separadores y espacios flexibles. Cada escritorio muestra sus tareas. Con clic derecho sobre un lanzador se puede editar, mover o quitar; desde el menú se puede anclar una aplicación. Arrastrá archivos desktop o ejecutables locales para agregarlos sin un modo de edición.

Las tareas pueden mostrar solo iconos o iconos con texto. Las ventanas se agrupan por aplicación dentro de cada escritorio, con un modo opcional que une lanzadores anclados y tareas abiertas. Dejá el puntero sobre una tarea para ver miniaturas; pulsá una para activar la ventana o cerrala desde la vista previa. Cada monitor puede tener su propio panel y lista de tareas, mientras el principal aloja la bandeja.

## Luvarek Dock

Desde Config elegí solo panel, solo dock o panel y dock. El modo solo dock incluye Dock completo, Dock modular y Diseño libre. Los dos últimos permiten mover, redimensionar y bloquear módulos independientes por pantalla, con superficies adaptadas al tema. Nova, Expand y Carousel organizan las categorías que no caben en la barra; los grupos de aplicaciones ofrecen búsqueda, paginación y distintas distribuciones. Genesis agrega una animación de inicio opcional en dos etapas.

## Menú de aplicaciones y lanzador de comandos

El menú agrupa aplicaciones por categorías y ofrece favoritos, recomendados, búsqueda y diseños alternativos. Se actualiza al instalar o quitar aplicaciones. Alt+Espacio o Alt+F2 abre el lanzador: buscá programas, archivos recientes y páginas de configuración, calculá expresiones, convertí unidades o ejecutá un comando. Las vistas previas de tareas muestran controles multimedia si la aplicación ofrece MPRIS.

## Reloj y bandeja del sistema

Pulsá el reloj para abrir el calendario, las notificaciones recientes y, opcionalmente, titulares de Google News por región. La rueda sobre el icono de sonido modifica el volumen en pasos de cinco por ciento; el botón central silencia y el mezclador permite elegir una salida. Batería, brillo, distribuciones de teclado y teclas multimedia funcionan cuando están disponibles los servicios y herramientas correspondientes.

## Temas globales y apariencia

Los temas globales coordinan colores Qt6, estilos GTK3, marcos de ventanas, menú, iconos, cursores, notificaciones y, opcionalmente, el panel. Luvarek es el predeterminado para usuarios nuevos; también se incluyen Marge, Ned, cuatro variantes de Aquarelle Dyno y Dark Teal Collection. Se conservan las preferencias existentes. Previsualizá los cambios en Config, creá un tema desde tu escritorio e importá o exportá archivos .luvarek-theme con créditos y licencias. GTK4/libadwaita no se tematiza por completo.

La apariencia no está limitada a un solo tema. Elegí independientemente los temas Qt y GTK, fuentes, iconos, cursores, tamaño del cursor y diseños del menú. Seguir colores GTK3 deriva una paleta Qt a partir de colores GTK, sin interpretar todo su CSS. Los temas GTK3 propios y Neon-Luvarek / Neon-Marge conservan los créditos originales. Cuando está habilitada la opción, los temas globales pueden aplicar el fondo incluido mediante ROX-Filer2-Qt y solicitar la actualización del escritorio. Aplicá un tema desde su página o mediante Aplicar o Aceptar de Config.

## Widgets de escritorio y Luvarek Compositor

ROX-Filer2-Qt proporciona el fondo y los iconos de almacenamiento. LUVAREK agrega un widget ligero de reloj o monitor del sistema por encima del fondo y debajo de las ventanas normales. Elegí su posición, ancho, intervalo de actualización, información de CPU y RAM, clima opcional y colores independientes. Luvarek Compositor está habilitado de forma predeterminada con XRender y permite esquinas redondeadas, sombras suaves y transparencia. OpenGL y los efectos avanzados son opcionales.

## Notificaciones y portapapeles

Las notificaciones permiten configurar posición, monitor, duración, opacidad y estilos, con historial reciente y No molestar programado; las alertas críticas siguen apareciendo. Super+V abre el historial del portapapeles con búsqueda: recuperá, fijá o eliminá entradas y elegí si el texto se conserva entre sesiones. Las imágenes quedan en memoria y se excluyen las copias marcadas como secretas por gestores compatibles. Borrar el historial guardado elimina también las entradas fijadas.

## Monitores y luz nocturna

La página Pantallas organiza los monitores gráficamente y ajusta resolución, frecuencia, rotación, reflexión, duplicación, extensión y escala cuando el controlador lo permite. Los perfiles recuerdan los conjuntos de monitores y los cambios sin confirmar se revierten. La luz nocturna usa gamma de XRandR para dar calidez a los colores por horario o permanentemente; depende del hardware y puede variar en máquinas virtuales.

## Capturas, atajos y sesión

Print captura toda la pantalla, Alt+Print la ventana activa y Shift+Print un área seleccionada. Las capturas se guardan como PNG y se copian al portapapeles. En Atajos podés editar combinaciones y agregar comandos. El inicio automático sigue XDG. La sesión incluye un agente Polkit, distribuciones de teclado configurables, bloqueo mediante una herramienta externa, suspensión por inactividad y cierre de sesión, reinicio o apagado mediante servicios compatibles.

El diálogo de cierre de sesión tiene identidad propia y confirma las acciones de energía en la misma ventana. Puede usar el fondo actual de ROX, una imagen personalizada o el fondo original de Luvarek, con oscurecimiento y desenfoque suave ajustables. Bloqueo y suspensión dependen del bloqueador y los servicios de energía instalados; las aplicaciones multimedia compatibles pueden impedir el bloqueo o la suspensión por inactividad durante la reproducción.

## Compatibilidad y futuro

LUVAREK se desarrolla en Essora GNU/Linux pero no está limitado a ella. Se compila con Qt 6.4 o posterior, usando /opt/essora/qt6, Qt del sistema o una ruta personalizada. X11 es la arquitectura actual; Wayland nativo requeriría un compositor nuevo y trabajo de integración, por lo que no hay una fecha prometida. Las pruebas, traducciones, accesibilidad, eficiencia y los temas de la comunidad son direcciones importantes del proyecto.

LUVAREK funciona actualmente en X11. Todavía no admite Wayland de forma nativa; se está considerando para el futuro. Nuestra prioridad es mejorar la estabilidad, el rendimiento, la accesibilidad y la personalización sin perder la sencillez del escritorio.

## Idiomas

Inglés, español, portugués, francés, alemán, italiano, catalán, húngaro, ruso, árabe, japonés y chino. El inglés es el predeterminado. La adaptación completa del escritorio de derecha a izquierda para árabe sigue pendiente.

GNU GPL-3.0-or-later · [essora.org](https://essora.org) · [LICENSES.md](LICENSES.md)

## Apariencia oficial

El tema global Luvarek (`luvarek`) usa la paleta exportada, los iconos Luvarek-Dark-Teal, los cursores Luvarek-Essence-Forest y GTK3 essora-outline-teal. Se conservan las preferencias existentes. ROX sigue controlando el fondo de pantalla. La rueda sobre las aplicaciones recorre las páginas de la categoría actual; sobre las pestañas superiores cambia de categoría.

La herramienta de capturas incluye una pestaña de grabación de pantalla con FFmpeg para X11/XLibre.
