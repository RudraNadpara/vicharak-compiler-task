// SimpleLang Test Program
// Goal: Exercise all language features (int, =, +, -, if, ==, numbers, identifiers)
int x;
int y;
int z;
int temp; // Added a temporary variable for robustness

// 1. Basic Assignment and Arithmetic
x = 5;
y = 15;
z = x + y; // z should be 20

// 2. Subtraction and Nested Expression
temp = (z - 10) + x; // temp = (20 - 10) + 5 = 15

// 3. Conditional Test (True Case)
if (temp == 15) {
// If true, set z to a distinct value (25)
z = x + x + x + x + x; // 5 * 5 = 25.
}

// 4. Conditional Test (False Case - Should be skipped)
if (z == 20) {
// This block should NOT execute because z is 25
temp = 0;
}

// FINAL EXPECTED STATE:
// x = 5
// y = 15
// z = 25
// temp = 15