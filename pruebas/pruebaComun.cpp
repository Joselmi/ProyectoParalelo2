// Pruebas de las funciones que comparten bolsaSerial.cpp y bolsaMPI.cpp.
// Cada prueba imprime OK o FALLA, y al final cuantas fallaron.
// Se compila desde la carpeta del proyecto con:
//   g++ pruebas/pruebaComun.cpp -o pruebas/pruebaComun

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

using namespace std;


// Copia de las funciones de bolsaSerial.cpp y bolsaMPI.cpp, que son las que se prueban.
// Si se cambia alguna alla, hay que copiarla tambien aqui.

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

int fallas = 0;


// Imprime el resultado de una prueba y lleva la cuenta de las que fallan
void revisar(string nombre, bool correcto) {
    if (correcto) {
        cout << "OK     " << nombre << "\n";
    } else {
        cout << "FALLA  " << nombre << "\n";
        fallas++;
    }
}


// Pruebas de las urls: pagina del libro, texto oficial y espejo
void probarUrls() {
    revisar("url de pagina a url de texto",
            urlDelTexto("https://www.gutenberg.org/ebooks/1513") == "https://www.gutenberg.org/cache/epub/1513/pg1513.txt");
    revisar("url de pagina con diagonal al final",
            urlDelTexto("https://www.gutenberg.org/ebooks/1513/") == "https://www.gutenberg.org/cache/epub/1513/pg1513.txt");
    revisar("url .txt se usa tal cual",
            urlDelTexto("http://mirrors.xmission.com/gutenberg/1/5/1/1513/1513-0.txt") == "http://mirrors.xmission.com/gutenberg/1/5/1/1513/1513-0.txt");
    revisar("nombre desde pagina", nombreDelLibro("https://www.gutenberg.org/ebooks/1513") == "pg1513");
    revisar("nombre desde texto oficial", nombreDelLibro("https://www.gutenberg.org/cache/epub/1513/pg1513.txt") == "pg1513");
    revisar("nombre desde espejo", nombreDelLibro("http://mirrors.xmission.com/gutenberg/1/5/1/1513/1513-0.txt") == "pg1513");
}


// Pruebas de los escenarios de la regla para separar palabras
void probarConteo() {
    map<string, int> conteo;

    string texto1 = "Hamlet, HAMLET! hamlet.";
    contarPalabras(texto1, 0, texto1.size(), conteo);
    revisar("mayusculas y puntuacion: hamlet = 3", conteo["hamlet"] == 3 && conteo.size() == 1);

    conteo.clear();
    string texto2 = "I am a man";
    contarPalabras(texto2, 0, texto2.size(), conteo);
    revisar("palabras de un caracter no cuentan",
            conteo.size() == 2 && conteo.count("am") == 1 && conteo.count("man") == 1);

    conteo.clear();
    string texto3 = "don't";
    contarPalabras(texto3, 0, texto3.size(), conteo);
    revisar("apostrofo: solo don", conteo.size() == 1 && conteo["don"] == 1);

    conteo.clear();
    string texto4 = "_hamlet_ caf\xc3\xa9 r2d2";
    contarPalabras(texto4, 0, texto4.size(), conteo);
    revisar("guion bajo y bytes no ASCII separan",
            conteo.size() == 3 && conteo["hamlet"] == 1 && conteo["caf"] == 1 && conteo["r2d2"] == 1);
}


// Prueba que repartir el texto en rebanadas da el mismo conteo que el texto completo,
// para todos los numeros de procesos de 1 a 8 y con un texto donde las fronteras
// caen a la mitad de muchas palabras
void probarRebanadas() {
    string texto = "To be, or not to be, that is the question: Whether 'tis nobler in the mind "
                   "to suffer the slings and arrows of outrageous fortune, or to take arms "
                   "against a sea of troubles. Supercalifragilistic word123 x";
    map<string, int> completo;
    contarPalabras(texto, 0, texto.size(), completo);

    for (int procesos = 1; procesos <= 8; procesos++) {
        map<string, int> suma;
        long long anterior = 0;
        bool continuas = true;
        for (int rank = 0; rank < procesos; rank++) {
            long long inicio = inicioDeRebanada(texto, rank, procesos);
            long long fin = finDeRebanada(texto, rank, procesos);
            // Cada rebanada debe empezar donde termino la anterior
            if (inicio != anterior) {
                continuas = false;
            }
            anterior = fin;

            map<string, int> parte;
            contarPalabras(texto, inicio, fin, parte);
            for (map<string, int>::iterator it = parte.begin(); it != parte.end(); ++it) {
                suma[it->first] += it->second;
            }
        }
        bool cubreTodo = (anterior == (long long) texto.size());
        revisar("rebanadas con " + to_string(procesos) + " procesos", suma == completo && continuas && cubreTodo);
    }

    // Mas procesos que caracteres: algunos procesos se quedan con rebanadas vacias
    string corto = "hola mundo";
    map<string, int> completoCorto;
    contarPalabras(corto, 0, corto.size(), completoCorto);
    map<string, int> sumaCorto;
    for (int rank = 0; rank < 16; rank++) {
        contarPalabras(corto, inicioDeRebanada(corto, rank, 16), finDeRebanada(corto, rank, 16), sumaCorto);
    }
    revisar("texto corto con 16 procesos", sumaCorto == completoCorto);
}


// Prueba el vocabulario y el csv con dos libros pequenos
void probarCsv() {
    int k = 2;
    string* libros = new string[k];
    libros[0] = "love love zounds";
    libros[1] = "love youth";
    string* nombres = new string[k];
    nombres[0] = "pg1";
    nombres[1] = "pg2";
    map<string, int>* conteos = new map<string, int>[k];
    map<string, int> vocabulario;

    contarLibros(libros, k, conteos, 0, 1);
    juntarVocabulario(conteos, k, vocabulario);
    revisar("vocabulario con 3 palabras", vocabulario.size() == 3 && vocabulario["love"] == 3);
    revisar("total de palabras", totalDePalabras(vocabulario) == 5);

    escribirCsv("pruebas/prueba.csv", nombres, conteos, k, vocabulario);
    string esperado = "libro,love,youth,zounds\npg1,2,0,1\npg2,1,1,0\n";
    revisar("csv con ceros donde no aparece la palabra", leerLibro("pruebas/prueba.csv") == esperado);
    remove("pruebas/prueba.csv");

    delete[] libros;
    delete[] nombres;
    delete[] conteos;
}


// Pruebas de los renglones que son rutas de archivos locales en lugar de urls
void probarArchivosLocales() {
    revisar("esUrl con http", esUrl("http://mirrors.xmission.com/gutenberg/1/5/1/1513/1513-0.txt"));
    revisar("esUrl con https", esUrl("https://www.gutenberg.org/ebooks/1513"));
    revisar("esUrl con ruta local es falso", !esUrl("textos/pg1513.txt"));
    revisar("esUrl con ruta de Windows es falso", !esUrl("C:\\libros\\pg1513.txt"));
    revisar("nombre desde ruta local", nombreDelLibro("textos/pg1513.txt") == "pg1513");

    // Se copia un archivo pequeno y se revisa que la copia tenga lo mismo
    ofstream archivo("pruebas/origen.txt", ios::binary);
    archivo << "love love zounds";
    archivo.close();
    bool copiado = copiarLibro("pruebas/origen.txt", "pruebas/copia.txt");
    revisar("copiar un archivo que existe", copiado && leerLibro("pruebas/copia.txt") == "love love zounds");

    // Si el archivo no existe la copia falla y no queda un archivo viejo
    bool copiadoFalso = copiarLibro("pruebas/no_existe.txt", "pruebas/copia.txt");
    ifstream viejo("pruebas/copia.txt");
    revisar("copiar un archivo que no existe falla", !copiadoFalso && !viejo.is_open());
    viejo.close();

    remove("pruebas/origen.txt");
    remove("pruebas/copia.txt");
}


int main() {
    probarUrls();
    probarArchivosLocales();
    probarConteo();
    probarRebanadas();
    probarCsv();
    cout << "\nPruebas que fallaron: " << fallas << "\n";
    return fallas;
}
