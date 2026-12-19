#pragma once

#include <QString>
#include <QVariantMap>

// A GraphQL API's schema read into what the project needs to use it:
// Project > Import API Description... with a GraphQL endpoint's address (its
// schema asked for by introspection), an introspection answer saved as JSON,
// or a schema in GraphQL's own language (.graphql, .gql).
//
//   GraphQl::read(text, apiName, address) ->
//     { ok, error, title, api: { name, baseUrl, graphql: "/graphql", headers, auth },
//       secrets: [], tables: [ an API table each, from a query field that lists records
//       (a list of them, or a connection's nodes): fields from the record's type, its pages
//       (first/after, limit/offset, page), its search, and the mutations that add, change and
//       delete one, as table.graphql (AppDatabase); + detail ],
//       other: ["query weather(city)", "mutation sendEmail(to, text)"] (for Db.graphql),
//       notes }
//
// Every request of such a table, and Db.graphql(api, query, variables), is
// a POST of { query, variables } to api.baseUrl + api.graphql.
namespace GraphQl {

QVariantMap read(const QByteArray &text, const QString &apiName, const QString &address = QString());
// a file, or the endpoint's address (asked for its schema)
QVariantMap load(const QString &pathOrUrl, const QString &apiName);
// worth trying as GraphQL: a .graphql/.gql file, an address ending in graphql, an introspection answer
bool looksLike(const QString &pathOrUrl);

// (the schema in GraphQL's language, as introspection's __schema)
QVariantMap parseSdl(const QString &text, QString *error);
// the introspection query
QString introspectionQuery();

} // namespace GraphQl
