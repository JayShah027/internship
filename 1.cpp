// Task - 1
#include <iostream>
#include <fstream>
#include <string>
using namespace std;
void writeFile(string filename) {
    ofstream file(filename); // open file in write mode (overwrite)
    if (!file) {
        cout << "Error opening file for writing!" << endl;
        return;
    }
    cout << "Enter text to write (end with 'STOP'):" << endl;
    string line;
    while (true) {
        getline(cin, line);
        if (line == "STOP") break;
        file << line << endl;
    }
    file.close();
    cout << "Data written successfully!" << endl;
}
void appendFile(string filename) {
    ofstream file(filename, ios::app); // append mode
    if (!file) {
        cout << "Error opening file for appending!" << endl;
        return;
    }
    cout << "Enter text to append (end with 'STOP'):" << endl;
    string line;
    while (true) {
        getline(cin, line);
        if (line == "STOP") break;
        file << line << endl;
    }
    file.close();
    cout << "Data appended successfully!" << endl;
}
void readFile(string filename) {
    ifstream file(filename); // open file in read mode
    if (!file) {
        cout << "Error opening file for reading!" << endl;
        return;
    }
    cout << "----- File Content -----" << endl;
    string line;
    while (getline(file, line)) {
        cout << line << endl;
    }
    file.close();
    cout << "------------------------" << endl;
}
int main() {
    string filename = "myfile.txt";
    int choice;
    do {
        cout << "\n=== File Management Tool ===\n";
        cout << "1. Write to file (overwrite)\n";
        cout << "2. Append to file\n";
        cout << "3. Read file\n";
        cout << "4. Exit\n";
        cout << "Enter choice: ";
        cin >> choice;
        cin.ignore(); // ignore leftover newline
        switch (choice) {
            case 1: writeFile(filename); break;
            case 2: appendFile(filename); break;
            case 3: readFile(filename); break;
            case 4: cout << "Exiting program...\n"; break;
            default: cout << "Invalid choice!\n";
        }
    } while (choice != 4);
    return 0;
}