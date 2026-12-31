"""Weather formulas. Temperatures are in F."""
import math


def dew_point(temperature, humidity):
    """The temperature at which this air would start to condense (Magnus formula)."""
    if temperature is None or humidity is None or not 0 < humidity <= 100:
        return None
    celsius = (temperature - 32) * 5 / 9
    gamma = math.log(humidity / 100) + 17.62 * celsius / (243.12 + celsius)
    return 243.12 * gamma / (17.62 - gamma) * 9 / 5 + 32
