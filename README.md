<p align="center"><img src="web/assets/logos/medjay-logo-neon.svg" alt="MedJay 2.0" width="480"></p>

<p align="center"><b>Ningún herido espera solo.</b><br>Un dron médico autónomo que lleva a un soldado herido lo necesario para no desangrarse, y vigila su torniquete. Todo lo decide QNX 8.0, en tiempo real.</p>

<p align="center"><a href="https://medjay-dron.pages.dev">medjay-dron.pages.dev</a> · QNX Global Hackathon 2026 · Robotics &amp; Medical</p>

---

## Qué es

MedJay 2.0 es un ala volante de 3,2 m con cuatro ventiladores escondidos dentro del ala. Despega en vertical y vuela a 120 km/h. Cuando llega, baja con un cable de 20 m un cofre con torniquete inflable, gasas, vendas, plasma y manta, sin aterrizar.

| | |
|---|---|
| Del aviso al cofre en el suelo, a 20 km | 13,5 min |
| Radio con un 20 % de reserva | ≈ 54 km |
| Torniquete hasta 229 mmHg | 7,6 s |
| Procesos de QNX que se hablan por mensajes | 17 |
| Pruebas automáticas | 58, todas en verde |

Las cifras del dron salen del diseño y de la simulación. Faltan el banco de pruebas y el vuelo.

## La web

Páginas estáticas en `web/`, sin framework ni paso de compilación:

| Página | Qué tiene |
|---|---|
| `index.html` | Portada |
| `mision.html` | La misión en 14 niveles |
| `diseno.html` | El dron en 3D (Three.js), cifras, cofre y riesgos |
| `simulacion.html` | Una misión simulada por el software en C y los 24 casos de prueba |
| `plan.html` | Qué falta hasta la entrega y quién lo hace |
| `marca.html` | Guía de marca: logotipo, colores, tipos y componentes |

Los estilos compartidos están en `web/assets/medjay.css` y los logotipos en `web/assets/logos/`.

Para verla, abre `web/index.html` en el navegador. Para probarla como en el servidor y publicarla en Cloudflare Pages:

```sh
npm install
npm run dev      # http://localhost:8788
npm run deploy   # publica en medjay-dron.pages.dev (requiere `npx wrangler login`)
```

## Equipo

| | |
|---|---|
| Javier Milán | Ingeniería mecánica: diseño del dron, misión y control del torniquete |
| Alejandro Palanca | Telecomunicaciones: procesos de QNX, radio y aviso cifrado |
| Marc Rausell | Biotecnología: constantes, triaje y contenido del cofre |
| Arnau Miquel | Multimedia: marca, estación de tierra y vídeo |

## Aviso

MedJay es un concepto para un hackathon, no un producto sanitario certificado.

## Licencia

[Apache 2.0](LICENSE).
