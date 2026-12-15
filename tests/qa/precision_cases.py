"""Supplementary arithmetic stress cases. Deltas should be reviewed by hand."""
from math import sqrt


def annual(*flows):
    # Independent Newton solver for conventional flows used only in this key.
    factor = 1.15
    for _ in range(40):
        pv = sum(flow / factor**year for year, flow in enumerate(flows))
        slope = sum(-year * flow / factor**(year+1) for year, flow in enumerate(flows))
        factor -= pv / slope
    return round(100 * (factor - 1), 2)


cases = [
    [
        ("I buy a secondary for 83.70 million today. Annual year-end distributions are 7, 19, 31 and 72 million, then nothing. Give the annual IRR to two decimal places in percent.", (annual(-83.7,7,19,31,72),)),
        ("Push the last receipt back exactly one year, with nothing in year four. Revised IRR, same precision?", (annual(-83.7,7,19,31,0,72),)),
        ("Instead, what last receipt in year five gets me exactly a 17% annual return? Keep the first three payments. Give millions to two decimals.", (round(83.7*1.17**5-7*1.17**4-19*1.17**3-31*1.17**2,2),)),
    ], [
        ("A fund has gross portfolio value of 718 million and debt of 132 million. I buy a 13% stake at 84% of equity NAV. To two decimals in millions, what do I pay?", (round((718-132)*.13*.84,2),)),
        ("Correction, ownership is 17.5%, and the seller received a $4.3 million distribution on this specific stake after the reference date. Dollar for dollar adjustment down. How much cash closes, two decimals?", (round((718-132)*.175*.84-4.3,2),)),
        ("Ignore the distribution and the pricing discount. If gross portfolio value drops 22% and debt stays fixed, what's the percentage decline in total equity NAV, to two decimals?", (round(718*.22/(718-132)*100,2),)),
    ], [
        ("I pay 74 million cash at closing and 13 million one year later. I receive 112 million exactly at year two. What is annual IRR to two decimal places in percent?", (round(100*((-13+sqrt(13**2+4*74*112))/(2*74)-1),2),)),
        ("We renegotiate the deferred 13 million. Pay it at exit instead. Same question and precision.", (round((sqrt((112-13)/74)-1)*100,2),)),
        ("New investment. A $100 million outlay, $230 million paid back after a year, and a mandatory $132 million payment by us at year two. Is the IRR unique? Give both positive solutions if not.", (10,20)),
    ],
]
