#ifndef LOGIN_PAGE_H
#define LOGIN_PAGE_H

#include <Arduino.h>

/**
 * Build the sign-in page for the device password.
 * @param message shown above the form, "" for none
 */
String buildLoginPage(const String& message);

#endif // LOGIN_PAGE_H
