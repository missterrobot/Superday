"""Held-out spoken prompts and independent numeric expectations, never sent together.

Amounts are in millions unless stated. Rates are in percentage points.
Each group is one fresh interview. A tuple means all requested results must
appear, a string identifies a qualitative response or a decision to stay quiet.
"""
from math import sqrt


def irr2(price, first, second):
    return 100 * ((first + sqrt(first**2 + 4 * price * second)) / (2 * price) - 1)


cases = [
    [
        ("We acquire a stake at 76% of a $125 million NAV. What's the purchase price and dollar discount?", (95, 30)),
        ("The manager writes NAV down to $110 million before close. Price stays fixed. What's the new percentage discount?", (100 * 15 / 110,)),
        ("Two years later we receive $135 million and no other flows. Gross MOIC and annual IRR?", (135 / 95, irr2(95, 0, 135))),
    ], [
        ("A secondary costs 65 million, pays 15 million after a year and another 75 million after two years, nothing else. What's the annual IRR?", (irr2(65, 15, 75),)),
        ("Actually, make the first distribution 25 million. New IRR and multiple?", (irr2(65, 25, 75), 100 / 65)),
        ("If both payments are deferred to the end of year three instead, what is annual IRR?", (100 * ((100 / 65)**(1/3)-1),)),
    ], [
        ("A fund calls 160 million, distributes 120 million, and has 104 million of NAV left. Give me DPI, RVPI and TVPI.", (.75, .65, 1.4)),
        ("Assume it sells half the remaining assets at carrying value and immediately distributes all proceeds. Recalculate all three.", (172 / 160, 52 / 160, 1.4)),
        ("And now write the remaining assets down 25%. What's TVPI?", ((172 + 52 * .75) / 160,)),
    ], [
        ("New deal. Entry EBITDA 42 million at eleven times, funded with 5 times debt and the rest equity. How much equity?", (252,)),
        ("Exit EBITDA is 53 million and we sell at nine times with $99 million net debt. What is exit equity and MOIC?", (378, 1.5)),
        ("What EBITDA at that same exit multiple and debt would clear 2.25 times money?", ((252 * 2.25 + 99) / 9,)),
    ], [
        ("An LP commits $300 million with $195 million called. What's undrawn and what percent has been called?", (105, 65)),
        ("The GP calls 40% of the unfunded amount. What's the incremental check and the amount still unfunded?", (42, 63)),
        ("Scratch that. Start again from the initial commitment and called capital. If the call is 20% of original commitment, what remains unfunded?", (45,)),
    ], [
        ("A 250 million revolver has 100 million drawn at 7%, with a 60 basis point fee on unused capacity. Full year cost?", (7.9,)),
        ("They draw another 60 million at the start of October, with no other changes. Give just the new annual cost in millions.", (115*.07+135*.006,)),
        ("Sorry I meant April, not October. Same extra draw. Total annual cost in millions?", (145*.07+105*.006,)),
    ], [
        ("A continuation fund invests 200 million all from LPs, exits after one year for 280 million, returns capital, pays an 8% simple pref, then splits remaining profits 80 to LPs and 20 to GP. No catch-up. Carry and LP proceeds?", (12.8,267.2)),
        ("What if we add a full GP catch-up to 20% of all profits? How much total carry now?", (16,)),
        ("What if the exit was only 210 million instead? How much carry?", (0,)),
    ], [
        ("Assume 40 million of new inventory is purchased for cash. No payables or taxes.", "context"),
        ("We sell the entire inventory for 64 million in cash. At sale alone what happens to net income and operating cash flow?", (24,64)),
        ("If instead the customer hasn't paid by period end, what is operating cash flow at sale?", (0,)),
    ], [
        ("What annual IRR does a 2.4 times gross multiple imply?", "missing time"),
        ("It's a single realization after four years, nothing else. Calculate it.", (100*(2.4**.25-1),)),
        ("And for a three-year hold?", (100*(2.4**(1/3)-1),)),
    ], [
        ("Total invested capital is 140 million. Only two investors, GP puts in 14 million and LP contributes 26 million. Does it tie and what shortfall do you get?", (100,)),
        ("I meant 126 million for the LP. What percentage of capital belongs to the GP?", (10,)),
        ("We get 196 million at exit. Profits are pro rata before 15% carry on the LP profit. No pref or fees. How much carry?", (7.56,)),
    ], [
        ("An LP owns 8% of a fund with $900 million NAV and $250 million uncalled commitments.", "context"),
        ("Nothing like a little capital call to ruin your morning, right?", "context"),
        ("We buy that entire LP interest at a 15% discount to NAV and assume the unfunded. What do we pay and what is total exposure including unfunded?", (61.2,81.2)),
    ], [
        ("If a business with 26 million EBITDA is acquired for", "wait"),
        ("twelve times, with 110 million gross debt and 18 million excess cash, what is the equity value?", (220,)),
        ("Hold on, ignore the cash and assume the debt was net debt. Revised equity value?", (202,)),
    ], [
        ("We pay $92 million for $100 million of reported NAV. The closing adjustment adds $7 million of seller-funded calls and deducts $13 million of distributions. What do we wire?", (86,)),
        ("Now assume the calls are unchanged but the distributions were only $3 million. What do we wire?", (96,)),
        ("Ignore that deal. What's the value of a perpetuity of $9 million a year starting a year from now at 12%?", (75,)),
    ], [
        ("If portfolio NAV is $640 million and NAV debt is $96 million, what's LTV against gross portfolio NAV?", (15,)),
        ("The portfolio is marked down by a quarter. What's the new LTV?", (20,)),
        ("The covenant is 18%. How much debt must be paid down with outside cash to get back to compliance?", (9.6,)),
    ], [
        ("Fund A paid in 50 million and got back 100 million. Fund B paid in 150 million and got back 180 million. No residuals. Aggregate MOIC?", (1.4,)),
        ("What is the simple unweighted average of the two multiples instead?", (1.6,)),
        ("Forget that question. Never mind.", "context"),
    ], [
        ("A fund earns 2% a year on 450 million of commitments in years one through three, then 1% on 300 million invested cost for two more years. Total management fees?", (33,)),
        ("What if invested cost falls to 200 million just for the fifth year? Revised cumulative fees?", (32,)),
        ("New topic. A company has a 35% tax rate and $8 million of deductible interest. What's the tax shield assuming full current use?", (2.8,)),
    ], [
        ("A single asset in a GP-led transaction sells for 540 million. Seller pays 1.5% transaction expenses on gross proceeds. What are net proceeds?", (531.9,)),
        ("Existing LPs roll 35% of those net proceeds. How much new buyer cash is needed for the rest?", (531.9 * .65,)),
        ("I said thirty-five but meant fifty. What is the revised new buyer check?", (531.9 * .50,)),
    ], [
        ("A sponsor invests 120 million today and sells for 180 million after two years with no dividends. What's IRR?", (irr2(120,0,180),)),
        ("Replace that with a one-year subscription line financing all 120 at 10% simple interest. LPs fund the payoff after year one. Same exit. LP multiple and IRR?", (180/132,100*(180/132-1))),
        ("How much exit cash is needed to hit 30% LP IRR with that line still in place?", (132 * 1.3,)),
    ],
]
