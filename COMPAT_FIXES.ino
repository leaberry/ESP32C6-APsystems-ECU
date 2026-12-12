// The return URL already includes the selected slot, if any.
void saveReturnUrl() {
  preferences.begin("my_data", false);
  preferences.putString("req", requestUrl);
  preferences.end();
}
