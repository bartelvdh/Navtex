/* 
     This file is part of libmicrohttpd
     (C) 2007, 2008 Christian Grothoff (and other contributing authors)

     This library is free software; you can redistribute it and/or
     modify it under the terms of the GNU Lesser General Public
     License as published by the Free Software Foundation; either
     version 2.1 of the License, or (at your option) any later version.

     This library is distributed in the hope that it will be useful,
     but WITHOUT ANY WARRANTY; without even the implied warranty of
     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
     Lesser General Public License for more details.

     You should have received a copy of the GNU Lesser General Public
     License along with this library; if not, write to the Free Software
     Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
*/
/**
 * @file https_server_example.c
 * @brief a simple HTTPS file server using TLS.
 *
 * Usage :
 *
 *  'http_fileserver_example HTTP-PORT SECONDS-TO-RUN'
 *
 * The certificate & key are required by the server to operate,  Omitting the
 * path arguments will cause the server to use the hard coded example certificate & key.
 *
 * 'certtool' may be used to generate these if required.
 *
 * @author Sagie Amir
 */


//#include "platform.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <microhttpd.h>
#include <sys/stat.h>
#include <gnutls/gnutls.h>
#include <cjson/cJSON.h>
//#include <gcrypt.h>
#include "../receiver/message_store.h"
#include "gps.h"

#ifndef STATIONS_FILE
#define STATIONS_FILE "/var/lib/navtex/stations.json"
#endif

#define BUF_SIZE 1024
#define MAX_URL_LEN 255

// TODO remove if unused
#define CAFILE "ca.pem"
#define CRLFILE "crl.pem"

#define EMPTY_PAGE "<html><head><title>File not found</title></head><body>File not found</body></html>"
#define TEST_PAGE "<html><head><title>test test test test test test</title></head><body>completed</body></html>"

static char *station_json;
static size_t station_json_size;

static int
load_station_json (void)
{
  FILE *file;
  long file_size;
  char *json;
  cJSON *document;

  file = fopen (STATIONS_FILE, "rb");
  if (file == NULL)
    {
      fprintf (stderr, "Failed to open station data %s: %s\n",
               STATIONS_FILE, strerror (errno));
      return -1;
    }

  if (fseek (file, 0, SEEK_END) != 0 ||
      (file_size = ftell (file)) < 0 ||
      (uintmax_t) file_size > (uintmax_t) SIZE_MAX - 1 ||
      fseek (file, 0, SEEK_SET) != 0)
    {
      fprintf (stderr, "Failed to determine the size of station data %s\n",
               STATIONS_FILE);
      fclose (file);
      return -1;
    }

  json = malloc ((size_t) file_size + 1);
  if (json == NULL)
    {
      fprintf (stderr, "Failed to allocate memory for station data\n");
      fclose (file);
      return -1;
    }

  if (fread (json, 1, (size_t) file_size, file) != (size_t) file_size)
    {
      fprintf (stderr, "Failed to read station data %s\n", STATIONS_FILE);
      free (json);
      fclose (file);
      return -1;
    }
  if (fclose (file) != 0)
    {
      fprintf (stderr, "Failed to close station data %s: %s\n",
               STATIONS_FILE, strerror (errno));
      free (json);
      return -1;
    }
  json[file_size] = '\0';

  document = cJSON_Parse (json);
  if (!cJSON_IsArray (document))
    {
      fprintf (stderr, "Station data %s must contain a JSON array\n",
               STATIONS_FILE);
      cJSON_Delete (document);
      free (json);
      return -1;
    }
  cJSON_Delete (document);

  station_json = json;
  station_json_size = (size_t) file_size;
  return 0;
}

static ssize_t
file_reader (void *cls, uint64_t pos, char *buf, size_t max)
{
  FILE *file = cls;

  (void) fseek (file, pos, SEEK_SET);
  return fread (buf, 1, max, file);
}

static void
file_free_callback (void *cls)
{
  FILE *file = cls;
  fclose (file);
}

static const char *
content_type_for_path (const char *path)
{
  const char *extension = strrchr (path, '.');

  if (extension == NULL)
    return "application/octet-stream";
  if (strcmp (extension, ".html") == 0)
    return "text/html; charset=utf-8";
  if (strcmp (extension, ".js") == 0)
    return "text/javascript; charset=utf-8";
  if (strcmp (extension, ".css") == 0)
    return "text/css; charset=utf-8";
  if (strcmp (extension, ".json") == 0 || strcmp (extension, ".map") == 0)
    return "application/json";
  if (strcmp (extension, ".svg") == 0)
    return "image/svg+xml";
  if (strcmp (extension, ".png") == 0)
    return "image/png";
  if (strcmp (extension, ".ico") == 0)
    return "image/x-icon";
  if (strcmp (extension, ".woff2") == 0)
    return "font/woff2";
  if (strcmp (extension, ".txt") == 0)
    return "text/plain; charset=utf-8";

  return "application/octet-stream";
}

/* HTTP access handler call back */
//static int
enum MHD_Result 
http_ahc (void *cls,
          struct MHD_Connection *connection,
          const char *url,
          const char *method,
          const char *version,
          const char *upload_data,
	  size_t *upload_data_size, void **ptr)
{
  static int aptr;
  struct MHD_Response *response;
  int ret;
  FILE *file;
  const char *file_path;
  struct stat buf;

  //printf("URL:%s len:%d\n",url,strlen(url));
  //printf("method: %s\n",method);
  if ( (0 != strcmp (method, MHD_HTTP_METHOD_GET))  &&  (0 != strcmp (method, MHD_HTTP_METHOD_POST)) && (0 != strcmp (method, "OPTIONS")) ) 
  {
    printf("unexpected method\n");
    return MHD_NO;              /* unexpected method */
  }
  if (&aptr != *ptr)
    {
      /* do never respond on first call */
      *ptr = &aptr;
      return MHD_YES;
    }
  *ptr = NULL;                  /* reset when done */
  if (strcmp (url, "/api/gps") == 0)
  {
      char *gps = gps_json ();
      if (gps == NULL)
      {
          fprintf (stderr, "Failed to create GPS JSON response\n");
          return MHD_NO;
      }

      response = MHD_create_response_from_buffer (strlen (gps),
                                                  (void *) gps,
                                                  MHD_RESPMEM_MUST_COPY);
      if (response == NULL)
      {
          free (gps);
          fprintf (stderr, "Failed to create GPS HTTP response\n");
          return MHD_NO;
      }
      MHD_add_response_header (response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      MHD_add_response_header (response, "Content-Type", "application/json; charset=utf-8");
      MHD_add_response_header (response, "Cache-Control", "no-store");
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
      free (gps);
  }
  else if (strcmp (url, "/api/stations") == 0)
  {
      response = MHD_create_response_from_buffer (station_json_size,
                                                  station_json,
                                                  MHD_RESPMEM_PERSISTENT);
      if (response == NULL)
      {
          fprintf (stderr, "Failed to create station data HTTP response\n");
          return MHD_NO;
      }
      MHD_add_response_header (response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      MHD_add_response_header (response, "Content-Type", "application/json; charset=utf-8");
      MHD_add_response_header (response, "Cache-Control", "no-store");
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
  }
  else if( strncmp(url,"/messagelist",11) == 0)
  {
      char *ml; 
      ml = get_message_list();
      response = MHD_create_response_from_buffer (strlen (ml),
						  (void *) ml,
						  MHD_RESPMEM_MUST_COPY);
      MHD_add_response_header(response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      //MHD_add_response_header(response, "Referrer-Policy", "no-referrer");
      MHD_add_response_header(response, "Content-Type", "text/html; charset=UTF-8");
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
      free(ml);
  }
  else if( strncmp(url,"/config",6) == 0)
  {
      char *ml; 
      ml = get_config();
      response = MHD_create_response_from_buffer (strlen (ml),
						  (void *) ml,
						  MHD_RESPMEM_MUST_COPY);
      MHD_add_response_header(response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      //MHD_add_response_header(response, "Referrer-Policy", "no-referrer");
      MHD_add_response_header(response, "Content-Type", "text/html; charset=UTF-8");
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
      free_json_str(ml);
  }
  else if (strcmp(url, "/devices") == 0)
  {
      char *devices = get_devices();
      if (devices == NULL)
      {
          fprintf(stderr, "Failed to create receiver device response\n");
          return MHD_NO;
      }

      response = MHD_create_response_from_buffer(strlen(devices), devices,
                                                  MHD_RESPMEM_MUST_COPY);
      if (response == NULL)
      {
          free(devices);
          fprintf(stderr, "Failed to create receiver device HTTP response\n");
          return MHD_NO;
      }
      MHD_add_response_header(response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      MHD_add_response_header(response, "Content-Type", "application/json; charset=utf-8");
      MHD_add_response_header(response, "Cache-Control", "no-store");
      ret = MHD_queue_response(connection, MHD_HTTP_OK, response);
      MHD_destroy_response(response);
      free(devices);
  }
  else if( strncmp(url,"/saveconfig",11) == 0)
  {
      const char *tag = MHD_lookup_connection_value(
              connection, MHD_GET_ARGUMENT_KIND, "tag");
      const char *value = MHD_lookup_connection_value(
              connection, MHD_GET_ARGUMENT_KIND, "value");
      char *path_copy = NULL;

      if (tag == NULL || value == NULL)
      {
          path_copy = strdup(url);
          if (path_copy == NULL)
          {
              return MHD_NO;
          }
          char *path_tag = strtok(path_copy, "/");
          tag = path_tag != NULL ? strtok(NULL, "/") : NULL;
          value = tag != NULL ? strtok(NULL, "/") : NULL;
      }
      if (tag == NULL || value == NULL)
      {
          free(path_copy);
          return MHD_NO;
      }

      char *saved = update_config((char *)tag, (char *)value);
      free(path_copy);
      if (saved == NULL)
      {
          return MHD_NO;
      }
      free(saved);
      response = MHD_create_response_from_buffer (0,
                                                  (void *) NULL,
                                                  MHD_RESPMEM_PERSISTENT);
      MHD_add_response_header(response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      //MHD_add_response_header(response, "Referrer-Policy", "no-referrer");
      MHD_add_response_header(response, "Content-Type", "text/html; charset=UTF-8");
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
  }
  else if(strncmp(url,"/messagetext",12) == 0)
  {
      unsigned int m_id; 
      char *mt;

      sscanf(url,"/messagetext/%u",&m_id);
      mt = get_message_text(m_id);
      response = MHD_create_response_from_buffer (strlen (mt),
                                                  (void *) mt,
                                                  MHD_RESPMEM_MUST_COPY);
      MHD_add_response_header(response, MHD_HTTP_HEADER_ACCESS_CONTROL_ALLOW_ORIGIN, "*");
      MHD_add_response_header(response, "Content-Type", "text/html; charset=UTF-8");
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
      free(mt);
  }
  else 
  {
    if( strcmp(url,"/") == 0)
    {
	  file_path = "index.html";
	  file = fopen (file_path, "r");
    	  if (file == NULL)
	  {
	  }
	  else
	  {
		stat (file_path, &buf);
	  }
    }
    else
    {
	    file_path = &url[1];
	    if ( (0 == stat (file_path, &buf)) &&
		       (S_ISREG (buf.st_mode)) )
	    {
		    file = fopen (file_path, "rb");
	    }
	    else
	    {
		    file = NULL;
	    }
    }


    if (file == NULL)
    {
      response = MHD_create_response_from_buffer (strlen (EMPTY_PAGE),
						  (void *) EMPTY_PAGE,
						  MHD_RESPMEM_PERSISTENT);
      ret = MHD_queue_response (connection, MHD_HTTP_NOT_FOUND, response);
      MHD_destroy_response (response);
    }
    else
    {
      response = MHD_create_response_from_callback (buf.st_size, 32 * 1024,     /* 32k PAGE_NOT_FOUND size */
                                                    &file_reader, file,
                                                    &file_free_callback);
      if (response == NULL)
	{
	  fclose (file);
	  return MHD_NO;
	}
      MHD_add_response_header (response, "Content-Type",
                               content_type_for_path (file_path));
      ret = MHD_queue_response (connection, MHD_HTTP_OK, response);
      MHD_destroy_response (response);
    }
  }

  return ret;
}

int
main (int argc, char *const *argv)
{
  struct MHD_Daemon *TLS_daemon;
  int port_nr;

  if (load_station_json () != 0)
    return 1;

  if (chdir(WEB_ROOT) != 0)
    perror("chdir() to webroot failed");

  if (argc == 2)
  { 
    port_nr = atoi(argv[1]);
  }
  else
  { 
    port_nr = 8080;
  }

  gps_start ("127.0.0.1:2947");
    
      /* TODO check if this is truly necessary -  disallow usage of the blocking /dev/random */
      /* gcry_control(GCRYCTL_ENABLE_QUICK_RANDOM, 0); */
      TLS_daemon =
        MHD_start_daemon (MHD_USE_THREAD_PER_CONNECTION,
				port_nr, 
				NULL, 
				NULL, 
				&http_ahc,
                          	NULL,
				MHD_OPTION_CONNECTION_TIMEOUT, 
				256,
                          	MHD_OPTION_END);

  if (TLS_daemon == NULL)
    {
      fprintf (stderr, "Error: failed to start TLS_daemon\n");
      return 1;
    }
  else
    {
      printf ("MHD daemon listening on port %d\n", port_nr);
    }


  for(;;)
  {
    sleep(62);
  }
  (void) getc (stdin);
  MHD_stop_daemon (TLS_daemon);
  return 0;
}
