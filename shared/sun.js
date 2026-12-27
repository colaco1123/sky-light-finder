// Low precision Sun position, good to a few hundredths of a degree.
const D = Math.PI / 180;

/** Unit vector to the Sun, equator of date. */
export function sunVector(date) {
  const n = date / 86400000 + 2440587.5 - 2451545;
  const g = (357.528 + 0.9856003 * n) * D, L = 280.46 + 0.9856474 * n;
  const lon = (L + 1.915 * Math.sin(g) + 0.02 * Math.sin(2 * g)) * D, e = (23.439 - 4e-7 * n) * D;
  return { x: Math.cos(lon), y: Math.cos(e) * Math.sin(lon), z: Math.sin(e) * Math.sin(lon) };
}
/** Altitude and compass direction in radians, from latitude, declination and hour angle. */
export function altAz(lat, dec, ha) {
  const sinAlt = Math.sin(lat) * Math.sin(dec) + Math.cos(lat) * Math.cos(dec) * Math.cos(ha);
  const az = Math.atan2(-Math.cos(dec) * Math.sin(ha), Math.sin(dec) * Math.cos(lat) - Math.cos(dec) * Math.cos(ha) * Math.sin(lat));
  return { alt: Math.asin(Math.max(-1, Math.min(1, sinAlt))), az: (az + 2 * Math.PI) % (2 * Math.PI) };
}
export function sunPosition(date, latDeg, lonDeg) {
  const v = sunVector(date), n = date / 86400000 + 2440587.5 - 2451545;
  const sidereal = (280.46062 + 360.98564737 * n + lonDeg) * D;
  return altAz(latDeg * D, Math.asin(v.z), sidereal - Math.atan2(v.y, v.x));
}
