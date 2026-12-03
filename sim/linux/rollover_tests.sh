#!/usr/bin/env bash
# ============================================================
#  Vuelta de millis(): ejecuta TODA la bateria en 32 bits (como el ESP8266: unsigned long = 32 bits) con el reloj que ve el
#  firmware arrancando en puntos criticos:
#    0x7FFFFC00  a 1 s de pasar de 2^31 (24,8 dias encendido: aqui fallaban comparaciones con signo contra un 0 inicial)
#    0xFFFFFC00  a 1 s de dar la vuelta de 2^32 (49,7 dias)
#    0xFFFFD000  a 12 s de la vuelta; 0xFFF00000  a 17 min (las suites largas la cruzan); 0xFF000000 y 0x7FFF0000 (valores enormes)
#  Con semilla fija (SIM_SEED=1): sin ella, micros() entra en la semilla del azar y algunas suites, muy ajustadas en tiempo,
#  cambian de resultado por el azar y no por la vuelta del reloj.
#  Uso:  ./rollover_tests.sh            (necesita gcc-multilib: sudo apt install gcc-multilib g++-multilib)
# ============================================================
cd "$(dirname "${BASH_SOURCE[0]}")" || exit 1
export SIM_M32=1 SIM_SEED=1
bad=0
for off in 0x00000000 0x7FFFFC00 0x7FFF0000 0xFF000000 0xFFF00000 0xFFFFD000 0xFFFFFC00; do
  out=$(SIM_MILLIS0=$off ./run_tests.sh 2>&1)
  res=$(echo "$out" | grep "Suites correctas")
  echo "SIM_MILLIS0=$off  $res"
  if ! echo "$res" | grep -q "51/51\|\([0-9]*\)/\1"; then
    bad=1; echo "$out" | grep "\[FAIL\]" | head -8
  fi
done
exit $bad
