namespace code_test {
void coverage() {
    const std::set<U> expected{0x42027221u, 0x42027223u, 0x42027224u, 0x42027226u, 0x42027229u,
                               0x4202722Bu, 0x4202722Du, 0x4202722Fu, 0x42027231u, 0x42027233u,
                               0x42027235u, 0x42027237u, 0x42027238u, 0x42027239u, 0x4202723Au,
                               0x4202723Cu, 0x4202723Eu, 0x42027240u, 0x42027242u, 0x42027244u,
                               0x42027246u, 0x42027248u, 0x42027249u, 0x4202724Au, 0x4202724Bu,
                               0x4202724Eu, 0x42027251u, 0x42027253u, 0x42027254u};
    const std::set<std::pair<U, U>> expected_edges{
        {0x42027221u, 0x42027223u}, {0x42027223u, 0x42027224u}, {0x42027224u, 0x42027226u},
        {0x42027226u, 0x42027229u}, {0x42027229u, 0x4202722Bu}, {0x4202722Bu, 0x4202722Du},
        {0x4202722Bu, 0x42027231u}, {0x4202722Du, 0x4202722Fu}, {0x4202722Fu, 0x42027248u},
        {0x42027231u, 0x42027233u}, {0x42027233u, 0x42027235u}, {0x42027233u, 0x4202723Au},
        {0x42027235u, 0x42027237u}, {0x42027237u, 0x42027238u}, {0x42027238u, 0x42027239u},
        {0x4202723Au, 0x4202723Cu}, {0x4202723Cu, 0x4202723Eu}, {0x4202723Cu, 0x42027242u},
        {0x4202723Eu, 0x42027240u}, {0x42027240u, 0x42027248u}, {0x42027242u, 0x42027244u},
        {0x42027244u, 0x42027246u}, {0x42027244u, 0x4202724Bu}, {0x42027246u, 0x42027248u},
        {0x42027248u, 0x42027249u}, {0x42027249u, 0x4202724Au}, {0x4202724Bu, 0x4202724Eu},
        {0x4202724Eu, 0x42027251u}, {0x42027251u, 0x42027253u}, {0x42027253u, 0x42027254u}};
    const std::set<U> expected_returns{0x42027239u, 0x4202724Au, 0x42027254u};
    check(rows == expected, "normal source traces cover exact original29 PC set");
    check(edges == expected_edges, "normal source traces cover exact original30 local edges");
    check(returns == expected_returns, "normal source traces reach all three actual RET sites");
    for (U pc : constructed_rows)
        check(expected.contains(pc), "constructed prefix stays in original row set");
}
}
