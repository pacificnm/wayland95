#pragma once

#include <QString>
#include <QVariantMap>

// An API's description (OpenAPI 3, or Swagger 2; JSON or YAML) read into
// what the project needs to use it: Project > Import API Description...
//
//   OpenApi::read(text, apiName) ->
//     { ok, error, title, version, api: { name, baseUrl, headers, auth },
//       secrets: [{ name, label, help }],     the sign-in's keys, as ${secret:...}
//       tables: [ an API table each: its endpoint's list, fields from its schema,
//                 what can be done (POST, PATCH/PUT, DELETE on endpoint/{id}),
//                 its pages and search if its parameters say; + detail (a line about it) ],
//       other: ["POST /orders/{id}/ship  Ship an order", ...] (for Db.callApi) }
namespace OpenApi {

QVariantMap read(const QByteArray &text, const QString &apiName);
// a file, or a web address
QVariantMap load(const QString &pathOrUrl, const QString &apiName);

// (YAML's block style, as API descriptions are written: mappings, lists,
// scalars plain and quoted, | and > text, [a, b] and {a: b}; not anchors)
QVariant parseYaml(const QByteArray &text, QString *error);

} // namespace OpenApi
