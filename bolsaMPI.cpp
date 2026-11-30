// Version paralela con MPI de la Bolsa de Palabras.
// Cada proceso cuenta una rebanada de cada libro y manda sus conteos al
// proceso maestro, que los suma, junta el vocabulario y escribe la matriz en
// resultados/bolsa_mpi.csv. El maestro tambien mide la version serial con las
// mismas funciones para calcular el speedup en la misma corrida.
//
// Compilar en Windows con MS-MPI:
//   g++ bolsaMPI.cpp -o bolsaMPI -I "C:\msmpi\Sdk\Include" -L "C:\msmpi\Sdk\Lib\x64" -lmsmpi
// Correr con q procesos:
//   mpiexec -n 4 .\bolsaMPI.exe urls.txt J
//   mpiexec -n 4 .\bolsaMPI.exe urls.txt J 10
//   mpiexec -n 4 .\bolsaMPI.exe textos.txt J   (con los libros guardados en textos/)
// El segundo argumento es la letra de la computadora y el tercero las repeticiones.

#include <mpi.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

using namespace std;

// El proceso 0 es el maestro: trae los libros, junta los conteos y escribe el csv
const int MASTER = 0;

// Etiquetas para distinguir los dos mensajes que manda cada proceso al maestro
const int ETIQUETA_TAMANO = 0;
const int ETIQUETA_TEXTO = 1;


// Funciones para traer los libros, contar las palabras y escribir el csv.
// bolsaSerial.cpp y bolsaMPI.cpp tienen exactamente las mismas, asi el serial
// y el paralelo cuentan igual y la diferencia de tiempo viene solo del paralelismo.

// Regresa verdadero si el caracter es un digito del 0 al 9
bool esDigito(char c) {
    if (c >= '0' && c <= '9') {
        return true;
    }
    return false;
}


// Saca el numero del libro del ultimo pedazo de la url.
// Por ejemplo de ".../ebooks/1513", de ".../pg1513.txt" y de ".../1513-0.txt"
// se obtiene "1513": se salta lo que no es digito y se toman los primeros digitos.
string numeroDelLibro(string url) {
    // Si la url termina en diagonal se le quita para no quedarnos con un pedazo vacio
    while (url.size() > 0 && url[url.size() - 1] == '/') {
        url = url.substr(0, url.size() - 1);
    }

    int ultimaDiagonal = url.rfind('/');
    string pedazo = url.substr(ultimaDiagonal + 1);

    int i = 0;
    while (i < (int) pedazo.size() && !esDigito(pedazo[i])) {
        i++;
    }

    string numero = "";
    while (i < (int) pedazo.size() && esDigito(pedazo[i])) {
        numero += pedazo[i];
        i++;
    }
    return numero;
}


// Nombre del libro que va en la primera columna del csv, por ejemplo "pg1513"
string nombreDelLibro(string url) {
    string numero = numeroDelLibro(url);
    if (numero == "") {
        return "libro";
    }
    return "pg" + numero;
}


// Convierte la url de la pagina de un libro en la url de su texto plano.
// Si la url ya termina en .txt se usa tal cual, asi tambien funcionan los espejos
// de Project Gutenberg. Si no, se arma la url del texto con el numero del libro.
string urlDelTexto(string url) {
    if (url.size() >= 4 && url.substr(url.size() - 4) == ".txt") {
        return url;
    }
    string numero = numeroDelLibro(url);
    return "https://www.gutenberg.org/cache/epub/" + numero + "/pg" + numero + ".txt";
}


// Quita espacios, tabuladores y el \r de Windows al principio y al final de un renglon
string limpiarRenglon(string renglon) {
    int inicio = 0;
    int fin = renglon.size();
    while (inicio < fin && (renglon[inicio] == ' ' || renglon[inicio] == '\t' || renglon[inicio] == '\r')) {
        inicio++;
    }
    while (fin > inicio && (renglon[fin - 1] == ' ' || renglon[fin - 1] == '\t' || renglon[fin - 1] == '\r')) {
        fin--;
    }
    return renglon.substr(inicio, fin - inicio);
}


// Cuenta cuantos libros tiene la lista, uno por renglon, sin contar renglones vacios.
// Cada renglon puede ser una url o la ruta de un archivo local.
// Sirve para saber de que tamano pedir los arreglos de libros.
int contarUrls(string ruta) {
    ifstream archivo(ruta);
    if (!archivo.is_open()) {
        return 0;
    }

    int total = 0;
    string renglon;
    while (getline(archivo, renglon)) {
        if (limpiarRenglon(renglon) != "") {
            total++;
        }
    }
    archivo.close();
    return total;
}


// Guarda en el arreglo urls cada renglon de la lista, en el mismo orden.
// Un renglon puede ser una url o la ruta de un archivo, se distinguen despues con esUrl.
void leerUrls(string ruta, string* urls) {
    ifstream archivo(ruta);
    int i = 0;
    string renglon;
    while (getline(archivo, renglon)) {
        string limpio = limpiarRenglon(renglon);
        if (limpio != "") {
            urls[i] = limpio;
            i++;
        }
    }
    archivo.close();
}


// Crea las carpetas donde se guardan los libros y los resultados, si no existen
void crearCarpetas() {
    filesystem::create_directory("libros");
    filesystem::create_directory("resultados");
}


// Ruta local donde se guarda el libro numero i
string rutaDelLibro(int i) {
    return "libros/libro_" + to_string(i) + ".txt";
}


// Regresa verdadero si el archivo existe y tiene al menos un byte.
// Sirve para revisar que una descarga o una copia si dejo el libro completo.
bool archivoConContenido(string ruta) {
    ifstream archivo(ruta, ios::binary);
    if (!archivo.is_open()) {
        return false;
    }
    archivo.seekg(0, ios::end);
    long long tamano = archivo.tellg();
    archivo.close();
    if (tamano <= 0) {
        return false;
    }
    return true;
}


// Regresa verdadero si el renglon de la lista es una url, es decir, si empieza
// con http:// o https://. Cualquier otro renglon se toma como la ruta de un
// archivo que ya esta en la computadora, por ejemplo textos/pg1513.txt.
bool esUrl(string renglon) {
    if (renglon.substr(0, 7) == "http://") {
        return true;
    }
    if (renglon.substr(0, 8) == "https://") {
        return true;
    }
    return false;
}


// Descarga un libro con curl y lo guarda en la ruta dada.
// -f hace que curl falle si el servidor responde con error (por ejemplo 404 o 503),
// -L sigue las redirecciones y -s no imprime la barra de progreso.
// Regresa falso si la descarga fallo o si el archivo quedo vacio.
bool descargarLibro(string url, string ruta) {
    // Se borra la copia anterior para no contar un libro viejo si la descarga falla
    remove(ruta.c_str());

    string comando = "curl -f -s -L -o \"" + ruta + "\" \"" + urlDelTexto(url) + "\"";
    int resultado = system(comando.c_str());
    if (resultado != 0) {
        return false;
    }
    return archivoConContenido(ruta);
}


// Copia un libro que ya esta guardado en la computadora a la ruta dada.
// Se copia a la misma carpeta libros/ donde quedan los libros descargados, asi
// el resto del programa (y la libreta de analisis) lee siempre del mismo lugar
// sin importar de donde vino el libro.
// Se usa la version de copy_file que guarda el error en una variable en lugar
// de lanzar una excepcion, para avisar con un mensaje normal si el archivo no existe.
// Regresa falso si el archivo no existe, no se pudo copiar o quedo vacio.
bool copiarLibro(string origen, string ruta) {
    // Se borra la copia anterior para no contar un libro viejo si la copia falla
    remove(ruta.c_str());

    if (!archivoConContenido(origen)) {
        return false;
    }
    error_code error;
    filesystem::copy_file(origen, ruta, filesystem::copy_options::overwrite_existing, error);
    if (error) {
        return false;
    }
    return archivoConContenido(ruta);
}


// Deja el libro de un renglon de la lista en la ruta dada: si el renglon es una
// url lo descarga, y si es la ruta de un archivo lo copia.
bool obtenerLibro(string renglon, string ruta) {
    if (esUrl(renglon)) {
        return descargarLibro(renglon, ruta);
    }
    return copiarLibro(renglon, ruta);
}


// Trae todos los libros de la lista a la carpeta libros/, descargando las urls
// y copiando los archivos locales. Si alguno falla avisa cual fue y regresa falso.
bool obtenerLibros(string* urls, int k) {
    for (int i = 0; i < k; i++) {
        if (esUrl(urls[i])) {
            cout << "Descargando " << urlDelTexto(urls[i]) << "\n";
        } else {
            cout << "Copiando " << urls[i] << "\n";
        }

        if (!obtenerLibro(urls[i], rutaDelLibro(i))) {
            if (esUrl(urls[i])) {
                cout << "No se pudo descargar " << urlDelTexto(urls[i]) << "\n";
            } else {
                cout << "No se pudo leer el archivo " << urls[i] << "\n";
            }
            return false;
        }
    }
    return true;
}


// Lee todo el archivo de un libro y lo regresa en un solo string
string leerLibro(string ruta) {
    ifstream archivo(ruta, ios::binary);
    stringstream contenido;
    contenido << archivo.rdbuf();
    archivo.close();
    return contenido.str();
}


// Regresa verdadero si el caracter forma parte de una palabra: letras ASCII y digitos.
// Todo lo demas (espacios, puntuacion, guion bajo, apostrofos y bytes que no son ASCII,
// como los acentos o las comillas curvas) separa palabras.
bool esParteDePalabra(char c) {
    if (c >= 'a' && c <= 'z') {
        return true;
    }
    if (c >= 'A' && c <= 'Z') {
        return true;
    }
    if (esDigito(c)) {
        return true;
    }
    return false;
}


// Pasa una letra mayuscula a minuscula, los demas caracteres los deja igual
char aMinuscula(char c) {
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 'a';
    }
    return c;
}


// Suma una palabra al diccionario, pero solo si tiene 2 o mas caracteres,
// como hace CountVectorizer por omision con la longitud de las palabras
void agregarPalabra(string palabra, map<string, int>& conteo) {
    if (palabra.size() >= 2) {
        conteo[palabra]++;
    }
}


// Cuenta las palabras del pedazo del texto que va de la posicion inicio
// hasta antes de la posicion fin. Recorre caracter por caracter: mientras sea
// parte de una palabra la va armando en minusculas, y cuando encuentra un
// separador suma la palabra que llevaba al diccionario y empieza otra.
void contarPalabras(string& texto, long long inicio, long long fin, map<string, int>& conteo) {
    string palabra = "";
    for (long long i = inicio; i < fin; i++) {
        char c = texto[i];
        if (esParteDePalabra(c)) {
            palabra += aMinuscula(c);
        } else {
            agregarPalabra(palabra, conteo);
            palabra = "";
        }
    }
    // La ultima palabra del pedazo no tiene separador despues, se suma aqui
    agregarPalabra(palabra, conteo);
}


// Calcula donde empieza la rebanada del texto que le toca a un proceso.
// La rebanada sin ajustar empieza en tamano * rank / procesos. Una palabra le
// pertenece al proceso en cuya rebanada cae su primer caracter, entonces si el
// inicio cae a la mitad de una palabra, esa palabra es del proceso anterior y
// el inicio se recorre hasta que la palabra termina.
long long inicioDeRebanada(string& texto, int rank, int procesos) {
    long long tamano = texto.size();
    long long inicio = tamano * rank / procesos;
    if (inicio > 0) {
        while (inicio < tamano && esParteDePalabra(texto[inicio]) && esParteDePalabra(texto[inicio - 1])) {
            inicio++;
        }
    }
    return inicio;
}


// La rebanada de un proceso termina justo donde empieza la del siguiente.
// Como los dos usan la misma regla, ninguna palabra se cuenta dos veces ni se pierde.
// Para el ultimo proceso el inicio del "siguiente" es el final del texto.
long long finDeRebanada(string& texto, int rank, int procesos) {
    return inicioDeRebanada(texto, rank + 1, procesos);
}


// Cuenta la rebanada que le toca a este proceso de cada uno de los k libros.
// Cada libro tiene su propio diccionario. Antes de contar se vacian los
// diccionarios para que cada repeticion empiece de cero.
// La version serial lo llama con rank 0 y 1 proceso, asi cuenta los libros completos.
void contarLibros(string* libros, int k, map<string, int>* conteos, int rank, int procesos) {
    for (int i = 0; i < k; i++) {
        conteos[i].clear();
        long long inicio = inicioDeRebanada(libros[i], rank, procesos);
        long long fin = finDeRebanada(libros[i], rank, procesos);
        contarPalabras(libros[i], inicio, fin, conteos[i]);
    }
}


// Junta en un solo diccionario todas las palabras que aparecen en algun libro.
// El valor es cuantas veces aparece la palabra sumando todos los libros.
// Como es un map, las palabras quedan en orden alfabetico, que es el orden
// de las columnas del csv.
void juntarVocabulario(map<string, int>* conteos, int k, map<string, int>& vocabulario) {
    vocabulario.clear();
    for (int i = 0; i < k; i++) {
        for (map<string, int>::iterator it = conteos[i].begin(); it != conteos[i].end(); ++it) {
            vocabulario[it->first] += it->second;
        }
    }
}


// Suma cuantas palabras se contaron en total en todos los libros
long long totalDePalabras(map<string, int>& vocabulario) {
    long long total = 0;
    for (map<string, int>::iterator it = vocabulario.begin(); it != vocabulario.end(); ++it) {
        total += it->second;
    }
    return total;
}


// Escribe la matriz de Bolsa de Palabras en csv.
// El primer renglon es "libro" seguido de todas las palabras del vocabulario,
// y despues va un renglon por libro con su nombre y cuantas veces aparece
// cada palabra en ese libro, con 0 si no aparece.
void escribirCsv(string ruta, string* nombres, map<string, int>* conteos, int k, map<string, int>& vocabulario) {
    // Se abre en modo binario para que en Windows los renglones terminen en \n y no en \r\n,
    // asi el csv sale exactamente igual en Windows y en Linux
    ofstream archivo(ruta, ios::binary);

    archivo << "libro";
    for (map<string, int>::iterator it = vocabulario.begin(); it != vocabulario.end(); ++it) {
        archivo << "," << it->first;
    }
    archivo << "\n";

    for (int i = 0; i < k; i++) {
        archivo << nombres[i];
        for (map<string, int>::iterator it = vocabulario.begin(); it != vocabulario.end(); ++it) {
            if (conteos[i].count(it->first) > 0) {
                archivo << "," << conteos[i].at(it->first);
            } else {
                archivo << ",0";
            }
        }
        archivo << "\n";
    }
    archivo.close();
}


// Explica como se usa el programa cuando faltan argumentos
void mostrarUso() {
    cout << "Uso: mpiexec -n procesos bolsaMPI archivoDeUrls [letraDeLaComputadora] [repeticiones]\n";
    cout << "Ejemplo: mpiexec -n 4 bolsaMPI urls.txt J 10\n";
    cout << "El archivo debe tener un libro por renglon: una url de Project Gutenberg\n";
    cout << "o la ruta de un archivo de texto, por ejemplo textos/pg1513.txt.\n";
}


// Convierte los conteos de este proceso en un solo texto para poder mandarlo
// por MPI. Cada renglon es "libro palabra cantidad", por ejemplo "0 love 10".
// Los diccionarios no se pueden mandar directo porque MPI solo manda arreglos
// de datos simples, como numeros o caracteres.
string conteosATexto(map<string, int>* conteos, int k) {
    ostringstream texto;
    for (int i = 0; i < k; i++) {
        for (map<string, int>::iterator it = conteos[i].begin(); it != conteos[i].end(); ++it) {
            texto << i << " " << it->first << " " << it->second << "\n";
        }
    }
    return texto.str();
}


// Lee el texto que mando otro proceso y suma cada conteo al diccionario del
// libro que le corresponde en el maestro
void sumarTexto(string& texto, map<string, int>* conteos) {
    istringstream entrada(texto);
    int libro;
    string palabra;
    int cantidad;
    while (entrada >> libro >> palabra >> cantidad) {
        conteos[libro][palabra] += cantidad;
    }
}


// Manda los conteos de este proceso al maestro con dos mensajes punto a punto:
// primero el tamano del texto, para que el maestro sepa cuanta memoria pedir,
// y despues el texto mismo
void mandarConteos(map<string, int>* conteos, int k) {
    string texto = conteosATexto(conteos, k);
    int tamano = texto.size();
    MPI_Send(&tamano, 1, MPI_INT, MASTER, ETIQUETA_TAMANO, MPI_COMM_WORLD);
    MPI_Send(texto.c_str(), tamano, MPI_CHAR, MASTER, ETIQUETA_TEXTO, MPI_COMM_WORLD);
}


// El maestro recibe los conteos de cada uno de los demas procesos, en orden,
// y los suma a sus propios conteos. Se usa MPI_Send y MPI_Recv en lugar de
// MPI_Reduce porque cada proceso tiene un vocabulario distinto y de distinto
// tamano, y MPI_Reduce solo suma arreglos de numeros del mismo tamano.
void recibirConteos(map<string, int>* conteos, int numProcesos) {
    for (int origen = 1; origen < numProcesos; origen++) {
        int tamano = 0;
        MPI_Recv(&tamano, 1, MPI_INT, origen, ETIQUETA_TAMANO, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

        char* buffer = new char[tamano];
        MPI_Recv(buffer, tamano, MPI_CHAR, origen, ETIQUETA_TEXTO, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        string texto(buffer, tamano);
        delete[] buffer;

        sumarTexto(texto, conteos);
    }
}


// Una corrida completa de la version paralela: cada proceso cuenta su rebanada
// de cada libro, los demas mandan sus conteos y el maestro los suma y junta
// el vocabulario. Al terminar, solo los conteos del maestro tienen el total.
void bolsaParalela(string* libros, int k, map<string, int>* conteos, map<string, int>& vocabulario,
                   int idProceso, int numProcesos) {
    contarLibros(libros, k, conteos, idProceso, numProcesos);
    if (idProceso != MASTER) {
        mandarConteos(conteos, k);
    } else {
        recibirConteos(conteos, numProcesos);
        juntarVocabulario(conteos, k, vocabulario);
    }
}


// Una corrida completa de la version serial: cuenta los libros completos y
// junta el vocabulario. Es lo mismo que hace bolsaSerial.cpp.
void bolsaSerial(string* libros, int k, map<string, int>* conteos, map<string, int>& vocabulario) {
    contarLibros(libros, k, conteos, 0, 1);
    juntarVocabulario(conteos, k, vocabulario);
}


// Cuenta cuantas celdas de la matriz son diferentes entre dos conteos.
// Revisa las palabras del primero contra el segundo, y luego las palabras
// que solo estan en el segundo.
int contarDiferencias(map<string, int>* a, map<string, int>* b, int k) {
    int diferencias = 0;
    for (int i = 0; i < k; i++) {
        for (map<string, int>::iterator it = a[i].begin(); it != a[i].end(); ++it) {
            if (b[i].count(it->first) == 0 || b[i].at(it->first) != it->second) {
                diferencias++;
            }
        }
        for (map<string, int>::iterator it = b[i].begin(); it != b[i].end(); ++it) {
            if (a[i].count(it->first) == 0) {
                diferencias++;
            }
        }
    }
    return diferencias;
}


// Agrega un renglon con los tiempos de esta corrida al archivo de tiempos.
// Si el archivo no existe todavia, primero escribe el encabezado.
void guardarTiempos(string ruta, string rutaUrls, int numProcesos, int k, double serial, double paralelo, double speedup) {
    bool existe = false;
    ifstream prueba(ruta);
    if (prueba.is_open()) {
        existe = true;
        prueba.close();
    }

    ofstream archivo(ruta, ios::app | ios::binary);
    if (!existe) {
        archivo << "urls,procesos,libros,serial,paralelo,speedup\n";
    }
    archivo << rutaUrls << "," << numProcesos << "," << k << "," << serial << "," << paralelo << "," << speedup << "\n";
    archivo.close();
}


int main(int argc, char* argv[]) {
    int numProcesos = 0;
    int idProceso = 0;

    MPI_Init(&argc, &argv);
    MPI_Comm_size(MPI_COMM_WORLD, &numProcesos);
    MPI_Comm_rank(MPI_COMM_WORLD, &idProceso);

    // El archivo de urls es obligatorio. Todos los procesos revisan los argumentos
    // y terminan juntos, pero solo el maestro imprime el mensaje.
    if (argc < 2) {
        if (idProceso == MASTER) {
            mostrarUso();
        }
        MPI_Finalize();
        return 1;
    }
    string rutaUrls = argv[1];

    // La letra distingue la computadora donde se corrio, como en el primer proyecto
    string equipo = "local";
    if (argc >= 3) {
        equipo = argv[2];
    }

    // Numero de veces que se repite la medicion para sacar el promedio
    int repeticiones = 10;
    if (argc >= 4) {
        repeticiones = atoi(argv[3]);
    }
    if (repeticiones < 1) {
        repeticiones = 1;
    }

    // Cada proceso lee la lista de urls por su cuenta, porque esta en el disco
    int k = contarUrls(rutaUrls);
    if (k == 0) {
        if (idProceso == MASTER) {
            cout << "No se encontro ninguna url en " << rutaUrls << "\n";
            mostrarUso();
        }
        MPI_Finalize();
        return 1;
    }

    // Arreglos con las urls, el nombre, el texto y el conteo de cada libro.
    // El maestro tiene ademas los conteos de la version serial para comparar.
    string* urls = new string[k];
    string* nombres = new string[k];
    string* libros = new string[k];
    map<string, int>* conteos = new map<string, int>[k];
    map<string, int>* conteosSerial = new map<string, int>[k];
    map<string, int> vocabulario;
    map<string, int> vocabularioSerial;

    leerUrls(rutaUrls, urls);
    for (int i = 0; i < k; i++) {
        nombres[i] = nombreDelLibro(urls[i]);
    }

    // Solo el maestro descarga o copia los libros a la carpeta libros/. Despues le
    // avisa a todos con MPI_Bcast si salio bien; los demas procesos se quedan
    // esperando ese aviso, asi nadie lee un libro antes de que este completo.
    // Si fallo, todos reciben 0 y terminan juntos, sin que nadie se quede esperando.
    int descargaCorrecta = 0;
    if (idProceso == MASTER) {
        crearCarpetas();
        if (obtenerLibros(urls, k)) {
            descargaCorrecta = 1;
        }
    }
    MPI_Bcast(&descargaCorrecta, 1, MPI_INT, MASTER, MPI_COMM_WORLD);
    if (descargaCorrecta == 0) {
        delete[] urls;
        delete[] nombres;
        delete[] libros;
        delete[] conteos;
        delete[] conteosSerial;
        MPI_Finalize();
        return 1;
    }

    // Cada proceso lee los libros del disco a su propia memoria. No se mide.
    for (int i = 0; i < k; i++) {
        libros[i] = leerLibro(rutaDelLibro(i));
    }

    // Version serial, solo en el maestro, mientras los demas esperan en la barrera.
    // Se mide con MPI_Wtime, el mismo reloj que la version paralela.
    double promedioSerial = 0;
    if (idProceso == MASTER) {
        // Corrida de calentamiento que no se mide, porque la primera siempre tarda mas
        bolsaSerial(libros, k, conteosSerial, vocabularioSerial);
        double suma = 0;
        for (int r = 0; r < repeticiones; r++) {
            double inicio = MPI_Wtime();
            bolsaSerial(libros, k, conteosSerial, vocabularioSerial);
            double fin = MPI_Wtime();
            suma = suma + (fin - inicio);
        }
        promedioSerial = suma / repeticiones;
    }
    MPI_Barrier(MPI_COMM_WORLD);

    // Corrida de calentamiento de la version paralela, que no se mide.
    // Tambien sirve para que cada proceso diga cuanto texto le toco.
    bolsaParalela(libros, k, conteos, vocabulario, idProceso, numProcesos);
    long long palabrasPropias = 0;
    if (idProceso != MASTER) {
        // En los demas procesos los conteos son solo de su rebanada
        map<string, int> propias;
        juntarVocabulario(conteos, k, propias);
        palabrasPropias = totalDePalabras(propias);
        cout << "Proceso " << idProceso << " de " << numProcesos << " leyo " << k << " libros y conto "
             << palabrasPropias << " palabras de sus rebanadas\n";
    }

    // Version paralela: todos empiezan juntos despues de la barrera, y el maestro
    // detiene el reloj cuando termino de sumar los conteos de todos y de juntar
    // el vocabulario. Ese es el tiempo de una repeticion.
    double sumaParalela = 0;
    for (int r = 0; r < repeticiones; r++) {
        MPI_Barrier(MPI_COMM_WORLD);
        double inicio = MPI_Wtime();
        bolsaParalela(libros, k, conteos, vocabulario, idProceso, numProcesos);
        double fin = MPI_Wtime();
        sumaParalela = sumaParalela + (fin - inicio);
    }

    if (idProceso == MASTER) {
        double promedioParalelo = sumaParalela / repeticiones;
        double speedup = promedioSerial / promedioParalelo;

        // Se comprueba que la matriz paralela sea identica a la serial
        int diferencias = contarDiferencias(conteos, conteosSerial, k);

        // La escritura del csv y de los tiempos no se mide
        string rutaCsv = "resultados/bolsa_mpi.csv";
        escribirCsv(rutaCsv, nombres, conteos, k, vocabulario);
        string rutaTiempos = "resultados/tiempos_" + equipo + ".csv";
        guardarTiempos(rutaTiempos, rutaUrls, numProcesos, k, promedioSerial, promedioParalelo, speedup);

        cout << "\nComputadora: " << equipo << "\n";
        cout << "Libros: " << k << "\n";
        cout << "Palabras contadas: " << totalDePalabras(vocabulario) << "\n";
        cout << "Palabras distintas (columnas): " << vocabulario.size() << "\n";
        if (diferencias == 0) {
            cout << "La matriz paralela es identica a la serial\n";
        } else {
            cout << "MISMATCH: la matriz paralela tiene " << diferencias << " celdas diferentes a la serial\n";
        }
        cout << "Procesos: " << numProcesos << "\n";
        cout << "Tiempo serial promedio:   " << promedioSerial << " s\n";
        cout << "Tiempo paralelo promedio: " << promedioParalelo << " s\n";
        cout << "Speedup: " << speedup << "x\n";
        cout << "Matriz escrita en " << rutaCsv << " y tiempos en " << rutaTiempos << "\n";
    }

    // Libera la memoria pedida
    delete[] urls;
    delete[] nombres;
    delete[] libros;
    delete[] conteos;
    delete[] conteosSerial;

    MPI_Finalize();
    return 0;
}
