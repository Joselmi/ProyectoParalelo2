# Bolsa de Palabras con MPI
## Integrantes
* Jose Luis Santiago Heredia, 208322
* Miguel Ángel Herrera, 206111

## Objetivo
Tenemos k libros de Project Gutenberg y queremos saber cuántas veces aparece cada palabra en cada libro. El resultado es una matriz de Bolsa de Palabras, como la que arma `CountVectorizer` de sklearn: un renglón por libro y una columna por cada palabra que aparece en alguno de los libros, con 0 cuando la palabra no está en ese libro. Los conteos pueden ser diferentes porque usamos otra regla para separar palabras y los archivos del ejemplo del enunciado ya venían procesados.

Contar palabras de libros grandes toma tiempo, así que hicimos una versión serial y una versión paralela con MPI, y comparamos sus tiempos con el speedup.

## Programa
### Entrada y salida
Los dos programas reciben un archivo de texto con un libro por renglón. Cada renglón puede ser una url de Project Gutenberg o la ruta de un archivo de texto que ya está en la computadora, como `textos/pg1513.txt`: si empieza con `http://` o `https://` es una url, y si no, es una ruta. Una misma lista puede mezclar las dos. La url puede ser la del texto del libro (termina en `.txt`) o la página del libro, como `https://www.gutenberg.org/ebooks/1513`, y en ese caso el programa arma la url del texto con el número del libro. El número de procesos se da al correr la versión paralela con `mpiexec -n q`.

Los libros con url se descargan cada vez que se corre el programa y los que tienen ruta se copian, y en los dos casos quedan en la carpeta `libros`. Así el resto del programa lee siempre del mismo lugar sin importar de dónde vino el libro. La matriz se escribe en la carpeta `resultados`: `bolsa_serial.csv` para el serial y `bolsa_mpi.csv` para MPI. El primer renglón es `libro` seguido de todas las palabras en orden alfabético, y en cada renglón siguiente va el nombre del libro (por ejemplo `pg1513`) y sus conteos.

En la carpeta hay siete listas:
* `urls.txt`: los seis libros del escenario del enunciado (El mercader de Venecia, Romeo y Julieta y Hamlet, dos veces cada uno), con las urls oficiales.
* `urls_grande.txt`: las obras completas de Shakespeare y cinco obras más, para tener más texto.
* `urls_espejo.txt` y `urls_espejo_grande.txt`: los mismos libros desde un espejo oficial de Project Gutenberg. Los agregamos porque el día que hicimos las pruebas gutenberg.org estaba en mantenimiento y respondía error 503.
* `textos.txt` y `textos_grande.txt`: los mismos libros que `urls.txt` y `urls_grande.txt`, en el mismo orden, pero leídos de la carpeta `textos`.
* `textos_colab.txt`: los seis libros que venían en la  libreta de Colab de clase (Canción de Navidad, Historia de dos ciudades, Hamlet, Romeo y Julieta, Oliver Twist y El mercader de Venecia), también de la carpeta `textos`.

La carpeta `textos` tiene nueve libros de Project Gutenberg en texto plano, guardados como `pg<número>.txt` (46, 98, 100, 730, 1513, 1515, 1522, 1524 y 1533). Los agregamos porque gutenberg.org estuvo fallando mucho, y así el programa se puede correr aunque no responda. Los bajamos del mismo espejo que usan las listas `urls_espejo`, sin modificarlos, así que con `textos.txt` y con `urls_espejo.txt` sale exactamente la misma matriz. La forma principal de correr el programa sigue siendo con las urls, como pide el enunciado; las listas de `textos` son la alternativa para cuando Project Gutenberg no responde o no hay internet.

### Regla para separar palabras
El texto se pasa a minúsculas y una palabra es una secuencia de letras (de la a a la z) y dígitos que tenga 2 o más caracteres. Cualquier otro carácter separa palabras: espacios, puntuación, apóstrofos, guion bajo y caracteres que no son ASCII, como las letras con acento o las comillas curvas. Por ejemplo, en `Hamlet, HAMLET! hamlet.` la palabra `hamlet` aparece 3 veces, en `I am a man` solo cuentan `am` y `man`, y `don't` cuenta como `don`.

Nuestra regla se parece a la que `CountVectorizer` usa por omisión, pero ese patrón también acepta guion bajo y letras con acento. Por ejemplo, en `_Hamlet_` nuestro programa cuenta `hamlet`, mientras que `CountVectorizer` por omisión cuenta `_hamlet_`. Por eso, aunque las matrices tienen la misma estructura, sus palabras y conteos pueden ser distintos. Para verificar nuestro programa usamos `CountVectorizer(lowercase=True, token_pattern=r"[a-z0-9]{2,}")`, que sigue nuestra regla. Se cuenta el texto completo tal como viene de Project Gutenberg, incluyendo el encabezado y la licencia cuando el archivo los trae (los archivos del espejo empiezan directo en el libro).

## Códigos
### Funciones comunes
`bolsaSerial.cpp` y `bolsaMPI.cpp` tienen copiadas exactamente las mismas funciones para traer los libros, contar y escribir el csv, para que el serial y el paralelo cuenten igual y la diferencia de tiempo venga solo del paralelismo:
* `urlDelTexto` y `nombreDelLibro` convierten la url de la página en la url del texto y sacan el nombre del libro.
* `contarUrls` y `leerUrls` leen el archivo de urls, igual que `contarPuntos` y `leerPuntos` en el primer proyecto.
* `esUrl` decide si un renglón de la lista es una url (empieza con `http://` o `https://`) o la ruta de un archivo.
* `descargarLibro` llama a `curl` y revisa que el archivo no haya quedado vacío. Usa la opción `-f` para que un error del servidor cuente como descarga fallida.
* `copiarLibro` copia un archivo local a la carpeta `libros` con `filesystem::copy_file` y también revisa que no haya quedado vacío.
* `obtenerLibros` recorre la lista y, según `esUrl`, descarga o copia cada libro. Si alguno falla, el programa avisa cuál fue y termina sin escribir la matriz.
* `contarPalabras` recorre un pedazo del texto carácter por carácter. Mientras el carácter sea letra o dígito va armando la palabra en minúsculas, y cuando encuentra un separador suma la palabra al diccionario `map<string, int>` del libro, si tiene 2 o más caracteres.
* `inicioDeRebanada` y `finDeRebanada` calculan qué pedazo de cada libro le toca a cada proceso en la versión MPI. El serial las usa con 1 proceso, así su pedazo es el libro completo.
* `juntarVocabulario` junta las palabras de todos los libros en un solo diccionario. Como es un `map`, las palabras ya quedan en orden alfabético, que es el orden de las columnas.
* `escribirCsv` escribe la matriz. Abre el archivo en modo binario para que en Windows y en Linux salga exactamente igual.

Las pruebas de estas funciones están en `pruebas/pruebaComun.cpp`, que tiene su propia copia de ellas. Revisan las urls, que `esUrl` distinga urls de rutas, la copia de archivos locales, los ejemplos de la regla de palabras, el csv y que repartir un texto en rebanadas con 1 a 16 procesos dé el mismo conteo que el texto completo.

### Serial
`bolsaSerial.cpp` lee las urls, descarga los libros, los lee a memoria y luego hace el conteo. Hace una corrida de calentamiento que no se mide y después repite 10 veces contar las palabras de todos los libros y juntar el vocabulario, y saca el promedio. Solo eso se mide: la descarga, la lectura de los archivos y la escritura del csv quedan fuera, en el serial y en el paralelo. El tiempo se mide con `clock()` como en el primer proyecto. En Linux `clock()` mide el tiempo de CPU del proceso y en Windows el tiempo transcurrido; como el serial corre en un solo hilo y no espera a nadie, los dos dan prácticamente lo mismo. Para calcular el speedup, la versión MPI mide tanto el serial como el paralelo con `MPI_Wtime()`.

Para comprobar que el serial es correcto se comparó contra `CountVectorizer` con la regla de arriba en `analisis.ipynb`, que lee los mismos archivos de `libros`. El vocabulario, el orden de las columnas y todos los conteos coinciden.

### MPI: cada proceso cuenta una rebanada de cada libro
En MPI cada proceso es un programa aparte con su propia memoria, y se identifica con su número, el rank, que va de 0 a q - 1. El proceso 0 es el maestro. El programa arranca con `MPI_Init`, `MPI_Comm_size` y `MPI_Comm_rank`, y termina con `MPI_Finalize`.

Solo el maestro descarga los libros. Después avisa a todos con `MPI_Bcast` si la descarga salió bien, y como los demás procesos se quedan esperando ese aviso, nadie lee un libro antes de que termine de bajarse. Si alguna descarga falló, todos terminan sin escribir nada. Luego cada proceso lee los libros del disco a su propia memoria, fuera del tiempo medido.

La primera idea fue repartir libros completos, un libro por proceso, pero tiene dos problemas: si hay menos libros que procesos, algunos procesos se quedan sin trabajo, y si un libro es mucho más grande que los demás, el proceso que lo cuenta decide el tiempo total. Por eso cada proceso cuenta la misma fracción de cada libro:
```
             libro 0                       libro 1
   +--------+--------+--------+   +----+----+----+
   |   P0   |   P1   |   P2   |   | P0 | P1 | P2 |   ...
   +--------+--------+--------+   +----+----+----+
```
La rebanada del proceso con rank r empieza en el carácter tamaño * r / q. El problema es que la división puede caer a la mitad de una palabra. La regla que usamos es que una palabra le pertenece al proceso en cuya rebanada cae su primer carácter. Entonces, si el inicio de una rebanada cae a la mitad de una palabra, se recorre hasta que la palabra termina, porque esa palabra la empezó el proceso anterior. Y cada rebanada termina justo donde empieza la siguiente. Como todos los procesos usan la misma regla, ninguna palabra se parte, se pierde ni se cuenta dos veces. Así todos cuentan casi la misma cantidad de texto, aunque haya 2 libros y 8 procesos.

Al terminar de contar, cada proceso tiene un diccionario por libro con los conteos de sus rebanadas, y hay que juntarlos en el maestro. `MPI_Reduce` no sirve directo porque solo suma arreglos de números del mismo tamaño en todos los procesos, y aquí cada proceso tiene un vocabulario distinto, de distinto tamaño y hecho de palabras. Por eso usamos comunicación punto a punto: cada proceso convierte sus diccionarios en un texto con un renglón `libro palabra cantidad` por entrada, y lo manda al maestro con dos `MPI_Send`, primero el tamaño del texto y luego el texto. El maestro hace `MPI_Recv` de cada proceso, lee los renglones y los suma a sus propios conteos. Al final junta el vocabulario y escribe el csv.

El tiempo de una repetición empieza después de un `MPI_Barrier`, para que todos arranquen juntos, y termina cuando el maestro acabó de sumar lo de todos y de juntar el vocabulario. Se mide con `MPI_Wtime`, que es tiempo de reloj de pared. Igual que en el serial, hay una corrida de calentamiento y luego se promedian 10 repeticiones.

Para calcular el speedup en la misma corrida, el maestro también corre la versión serial (las mismas funciones sobre los libros completos, igual que `bolsaSerial.cpp`) mientras los demás esperan en una barrera. Así el tiempo serial y el paralelo salen del mismo reloj, de los mismos datos y de la misma corrida. El speedup es el tiempo serial entre el tiempo paralelo. Al final el maestro compara su matriz contra la serial celda por celda, imprime si son idénticas y agrega un renglón a `resultados/tiempos_<letra>.csv` con el archivo de urls, los procesos, los libros, los dos tiempos y el speedup.

## Resultados
### Equipos
Igual que en el primer proyecto, los archivos de tiempos terminan con una letra para distinguir la computadora: J para la de José Luis y M para la de Miguel.
* José Luis: Intel Core i3 1115G4, con 2 núcleos físicos y 4 cores virtuales, Windows 10, g++ 16.1.0 de MSYS2 y MS-MPI. Se probaron 1, 2, 4 y 8 procesos.
* Miguel: AMD Ryzen AI 7 350, con 8 núcleos físicos y 16 cores virtuales, Ubuntu en WSL2 con g++ 15.2.0 y OpenMPI. Se probaron 1, 4, 8 y 16 procesos.

Los programas se compilaron sin opciones de optimización, igual que en el primer proyecto, y con los mismos comandos en las dos computadoras.

### Verificación
En todas las corridas el programa imprimió que la matriz paralela es idéntica a la serial, y `bolsa_mpi.csv` es igual byte por byte a `bolsa_serial.csv`. También se probaron los casos difíciles: 2 libros con 8 procesos (más procesos que libros), 1 solo proceso y 16 procesos sobre un texto de 10 caracteres en las pruebas, donde varios procesos se quedan con rebanadas vacías. La comparación contra `CountVectorizer` está en `analisis.ipynb`.

### Tiempos en la computadora de José Luis
Corrimos 5 veces cada combinación de lista y número de procesos con el ciclo de la sección de abajo. Las tablas tienen el promedio de las 5 corridas, y la última columna el speedup más bajo y el más alto que salieron.

Lista chica, los seis libros del enunciado (154,650 palabras y 7,358 columnas):

| Procesos | Serial (s) | Paralelo (s) | Speedup | Rango del speedup |
|---|---|---|---|---|
| 1 | 0.169 | 0.171 | 0.99 | 0.92 a 1.05 |
| 2 | 0.170 | 0.117 | 1.45 | 1.42 a 1.50 |
| 4 | 0.163 | 0.121 | 1.36 | 1.12 a 1.48 |
| 8 | 0.175 | 0.125 | 1.42 | 1.23 a 1.81 |

Lista grande, las obras completas de Shakespeare y cinco obras más (24,851 columnas):

| Procesos | Serial (s) | Paralelo (s) | Speedup | Rango del speedup |
|---|---|---|---|---|
| 1 | 1.119 | 1.131 | 0.99 | 0.88 a 1.04 |
| 2 | 1.095 | 0.744 | 1.50 | 1.11 a 1.67 |
| 4 | 1.167 | 0.622 | 1.88 | 1.72 a 2.16 |
| 8 | 1.106 | 0.615 | 1.80 | 1.73 a 1.89 |

![Tiempo serial contra paralelo](graficas/tiempos_J.png)

![Speedup](graficas/speedup_J.png)

En las gráficas la barra es el promedio y la línea negra va de la corrida más baja a la más alta. Los números de cada corrida están en `resultados/tiempos_J.csv`.

Con 1 proceso el speedup queda alrededor de 1 porque es el mismo trabajo que el serial más el costo de arrancar MPI. Con 2 procesos o más el promedio pasa de 1.2 en todos los casos. De las 30 corridas con 2 procesos o más, solo dos quedaron abajo de 1.2: una de 1.12 con la lista chica y 4 procesos, y una de 1.11 con la lista grande y 2 procesos. Con la lista chica los tiempos son de décimas de segundo, así que cualquier otro programa que use la computadora en ese momento mueve mucho el resultado. Con la lista grande hay más texto por proceso y con 4 y 8 procesos todas las corridas quedaron entre 1.72 y 2.16.

### Por qué el speedup no llega a 4 con 4 procesos
Medimos por separado cada parte de la versión paralela con la lista chica y 4 procesos (promedio por repetición):

| Parte | Quién la hace | Tiempo (s) |
|---|---|---|
| Contar su rebanada | todos, en paralelo | 0.063 a 0.067 |
| Mandar sus conteos | procesos 1, 2 y 3 | 0.005 a 0.012 |
| Recibir y sumar los conteos | solo el maestro | 0.035 |
| Juntar el vocabulario | solo el maestro | 0.019 |

Hay dos razones. La primera es que contar con 4 procesos no tarda la cuarta parte que en serial (0.143 s), sino un poco menos de la mitad, porque la computadora solo tiene 2 núcleos físicos y los 4 cores virtuales los comparten. Por eso con 8 procesos tampoco mejora mucho más. La segunda es que juntar los conteos lo hace solo el maestro, uno después de otro, y eso es casi la mitad del tiempo paralelo. Es la Ley de Amdahl: la parte serial limita el speedup sin importar cuántos procesos haya. Con la lista grande la parte de contar pesa más que la de juntar (granularidad más gruesa), y por eso el speedup es más alto y más estable.

### Tiempos en la computadora de Miguel
Corrimos 5 veces cada combinación de lista y número de procesos, con 10 repeticiones por corrida. Usamos `textos.txt` y `textos_grande.txt` para leer los libros guardados en la computadora. Las tablas muestran el promedio de las 5 corridas y el rango de los speedups.

Lista chica, los seis libros del enunciado (154,650 palabras y 7,358 columnas):

| Procesos | Serial (s) | Paralelo (s) | Speedup | Rango del speedup |
|---|---|---|---|---|
| 1 | 0.208 | 0.207 | 1.01 | 0.90 a 1.13 |
| 4 | 0.214 | 0.104 | 2.06 | 1.97 a 2.19 |
| 8 | 0.236 | 0.099 | 2.38 | 2.27 a 2.49 |
| 16 | 0.286 | 0.139 | 2.12 | 1.77 a 2.45 |

Lista grande, las obras completas de Shakespeare y cinco obras más (1,044,835 palabras y 24,851 columnas):

| Procesos | Serial (s) | Paralelo (s) | Speedup | Rango del speedup |
|---|---|---|---|---|
| 1 | 1.400 | 1.380 | 1.02 | 0.97 a 1.08 |
| 4 | 1.498 | 0.496 | 3.02 | 2.81 a 3.15 |
| 8 | 1.619 | 0.378 | 4.29 | 4.18 a 4.48 |
| 16 | 1.913 | 0.449 | 4.29 | 3.75 a 4.71 |

En las 40 corridas la matriz paralela fue idéntica a la serial. Con 4, 8 y 16 procesos todos los speedups superaron 1.2. En estas pruebas el mejor promedio con la lista chica fue con 8 procesos; con la lista grande los promedios de 8 y 16 procesos fueron parecidos. Los tiempos y speedups de cada corrida están en `resultados/tiempos_M.csv`.

![Tiempo serial contra paralelo, computadora de Miguel](graficas/tiempos_M.png)

![Speedup, computadora de Miguel](graficas/speedup_M.png)

### Comparación entre las dos computadoras
![Speedup en las dos computadoras](graficas/comparacion.png)

Las dos computadoras pasan la meta de 1.2x con cualquier número de procesos mayor a 1, y con 1 proceso las dos quedan alrededor de 1x, porque es el mismo trabajo que el serial. La de Miguel saca más speedup porque tiene 8 núcleos físicos contra 2. En la de José Luis el speedup deja de crecer después de 4 procesos, que son sus 4 cores virtuales, y en la de Miguel sigue creciendo hasta 8, que son sus núcleos físicos. Con 16 procesos ya no mejora: los cores virtuales comparten núcleo y el maestro tiene que recibir y sumar él solo los conteos de más procesos, que es la parte serial de la Ley de Amdahl. En las dos computadoras la lista grande da más speedup que la chica, porque hay más texto que contar por proceso y la parte de juntar pesa menos.

Hay un detalle en los tiempos de Miguel. En la computadora de José Luis el serial tarda casi lo mismo sin importar cuántos procesos se lancen, pero en la de Miguel crece: con la lista grande pasa de 1.40 s con 1 proceso a 1.91 s con 16. Lo más probable es que mientras el maestro corre el serial, los demás procesos esperan en `MPI_Barrier` revisando una y otra vez si ya pueden seguir, y esa espera activa ocupa núcleos y hace que el procesador baje su frecuencia. Así el serial sale más lento de lo que sería solo y el speedup de la misma corrida sale más alto. Si en lugar de eso se divide siempre entre el serial de la corrida con 1 proceso, el speedup queda así:

| Procesos | José Luis, chica | José Luis, grande | Miguel, chica | Miguel, grande |
|---|---|---|---|---|
| 1 | 0.99 | 0.99 | 1.01 | 1.01 |
| 2 | 1.44 | 1.50 | | |
| 4 | 1.40 | 1.80 | 2.00 | 2.82 |
| 8 | 1.36 | 1.82 | 2.10 | 3.71 |
| 16 | | | 1.50 | 3.12 |

Con esta forma de medir todos los casos con más de 1 proceso siguen pasando la meta de 1.2x. En la computadora de José Luis casi nada cambia, y en la de Miguel se ve más claro que 8 procesos es el mejor caso y que con 16 empeora. El cálculo está en la sección 4 de `analisis.ipynb`.

## Cómo compilar y correr
Desde la carpeta del proyecto, en la computadora de José Luis (Windows con g++ de MSYS2):
```
g++ bolsaSerial.cpp -o bolsaSerial
.\bolsaSerial.exe urls.txt J
```
El segundo argumento es la letra de la computadora y es opcional. Se puede agregar un tercero con el número de repeticiones, por ejemplo ` .\bolsaSerial.exe urls.txt J 5`.

La versión MPI se compila con el SDK de MS-MPI y se corre con `mpiexec`, donde `-n` es el número de procesos:
```
g++ bolsaMPI.cpp -o bolsaMPI -I "C:\msmpi\Sdk\Include" -L "C:\msmpi\Sdk\Lib\x64" -lmsmpi
mpiexec -n 4 .\bolsaMPI.exe urls.txt J
```

En la computadora de Miguel (Ubuntu en WSL2 con OpenMPI):
```
g++ bolsaSerial.cpp -o bolsaSerial
mpic++ bolsaMPI.cpp -o bolsaMPI
./bolsaSerial urls.txt M
mpirun -n 4 ./bolsaMPI urls.txt M
```

Si gutenberg.org no responde, se pueden usar las listas `urls_espejo.txt` y `urls_espejo_grande.txt` en lugar de `urls.txt` y `urls_grande.txt`. Y si tampoco responde el espejo o no hay internet, se usan las listas con los libros guardados en `textos`:
```
.\bolsaSerial.exe textos.txt J
mpiexec -n 4 .\bolsaMPI.exe textos_grande.txt J
```

### Experimento completo
Para las gráficas corrimos 5 veces cada combinación de lista y número de procesos. Cada corrida agrega su renglón a `resultados/tiempos_<letra>.csv`, así que basta con repetir el mismo ciclo. En PowerShell, en la computadora de José Luis:
```
foreach ($ronda in 1..5) {
    foreach ($lista in "urls.txt", "urls_grande.txt") {
        foreach ($q in 1, 2, 4, 8) {
            mpiexec -n $q .\bolsaMPI.exe $lista J
        }
    }
}
```

En bash, en la computadora de Miguel:
```
for ronda in 1 2 3 4 5; do
    for lista in textos.txt textos_grande.txt; do
        for q in 1 4 8 16; do
            mpirun -n $q ./bolsaMPI $lista M
        done
    done
done
```
Si `mpirun` dice que no hay suficientes lugares para 16 procesos, es porque OpenMPI cuenta núcleos físicos y no cores virtuales; se arregla agregando `--oversubscribe` después de `mpirun`.

### Libreta de análisis
`analisis.ipynb` tiene cuatro partes. La primera repite paso a paso la libreta de Colab de que vimos en clase con sus mismos seis libros, leídos de `textos/` con `textos_colab.txt`: el corpus etiquetado `df_corpus`, la matriz dispersa y la densa, el vocabulario y el archivo `resultados/vocab.txt`. También explica por qué los conteos no son iguales a los de su ejemplo: sus archivos ya venían sin palabras vacías, y `CountVectorizer` por omisión acepta guion bajo y letras que no son ASCII. Con esos seis libros eso cambia 191 columnas de 17714, casi todas palabras en cursiva como `_exeunt`. La segunda parte compara la matriz del programa contra `CountVectorizer` con nuestra regla, la tercera dibuja las gráficas de tiempos y speedup de cada computadora a partir de los archivos de tiempos, y la cuarta compara las dos computadoras. La primera parte solo necesita la carpeta `textos`; para las otras dos hay que correr antes `bolsaSerial` y `bolsaMPI` con la misma lista, porque la verificación lee los libros de `libros/` y los dos csv. Necesita numpy, pandas, matplotlib y sklearn, que se instalan con `pip install numpy pandas matplotlib scikit-learn`. Desde VS Code se abre la libreta y se elige como kernel el Python donde se instalaron; desde la terminal, en la carpeta del proyecto, se corre completa con:
```
jupyter nbconvert --to notebook --execute --inplace analisis.ipynb
```
También se puede abrir con `jupyter notebook` o subirla a Colab junto con las carpetas `libros` y `resultados`.

### Libreta para revisar un texto nuevo
`revisar_texto.ipynb` es una libreta más chica para cuando se quiere probar el programa con un libro nuevo. Primero se arma una lista con el libro, por ejemplo `nuevo.txt` con el renglón `textos/nuevo.txt` o una url de Project Gutenberg, y se corre `bolsaMPI` con esa lista y una letra distinta de J y de M, para no mezclar la prueba con los tiempos del experimento:
```
foreach ($q in 1, 2, 4) { mpiexec -n $q .\bolsaMPI.exe nuevo.txt P }
```
Luego, en la primera celda de código de la libreta se ponen el nombre de la lista y la letra, y se corre completa. La libreta muestra cuántas palabras y columnas tiene cada libro y sus palabras más comunes, compara `resultados/bolsa_mpi.csv` contra `CountVectorizer` con nuestra regla y dibuja el speedup de esa lista con cada número de procesos que se probó.

Para correr las pruebas de las funciones comunes:
```
g++ pruebas/pruebaComun.cpp -o pruebas/pruebaComun
.\pruebas\pruebaComun.exe
```
